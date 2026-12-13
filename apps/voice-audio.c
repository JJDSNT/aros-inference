/* Persistent audio process: see voice-audio.h for the protocol.
 *
 *   voice-audio EVENTPORT
 *
 * One loop serves capture blocks, playback completions, owner commands and
 * returned events; every step is bounded, and nothing here waits for
 * inference. Capture runs continuously at 16 kHz through an AHI record hook
 * that copies blocks into a ring and signals this task (the sampler used by
 * the voice probes, made continuous). Playback uses the TB4 chunk queue.
 * Endpointing uses the WebRTC VAD and the shared endpoint contract, as
 * dialogue-capture did per turn. */
#include <devices/ahi.h>
#include <dos/dos.h>
#include <exec/memory.h>
#include <proto/ahi.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <utility/hooks.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "common_audio/vad/include/webrtc_vad.h"
#include "endpoint.h"
#include "voice-audio.h"
#include "voice-playback.h"

struct Library *AHIBase;

/* 256 capture blocks (5.12 s): a remote audio route such as WSLg/RDP can
   deliver the microphone in bursts after short stalls. */
enum { ring_slots = 256, event_pool = 24, max_utterance = 12 * VOICE_AUDIO_RATE,
       preroll = 5 * VOICE_AUDIO_FRAME, /* as dialogue-capture: the qualified STT input */ default_wait = 12, playback_limit = 8,
       audio_priority = 5 };

struct Block {
    int16_t samples[VOICE_AUDIO_FRAME];
    uint64_t first;
};

/* Written by the record hook, read by the loop under Forbid. */
struct Ring {
    struct Block blocks[ring_slots];
    unsigned head, count, received, dropped, invalid;
    uint64_t next_sample;
    struct Task *task;
    ULONG signal;
};

static struct Ring ring;
static struct MsgPort *control, *events, *returns;
static struct VoiceAudioEvent pool[event_pool];
static unsigned char busy[event_pool];
static unsigned free_events = event_pool;
static struct VoicePlayback playback;
static int playback_open, playback_active;
/* A reply is under way (from a listen armed through it): its generation
   may still precede any audio, so the listen's silence wait does not count
   yet. Ends with REPLY_DONE, ABORT or a barge-in. */
static int reply_pending;
/* Diagnostics for one playback: capture blocks taken while it was active,
   their loudest level, and when it started. */
static unsigned playing_blocks;
static double playing_peak, playing_since;
static int16_t utterance[max_utterance];
/* Echo tail guard, half duplex only. After playback drains, the reply's
 * tail can still reach the capture (device and route latency, the room), and
 * a half-duplex listen would take the assistant's own voice as a turn. So a
 * listen ignores capture for VoiceEchoGuard seconds after the last drain:
 * an experimental setting of the audio route, default 0.6 s (measured on the
 * WSLg/RDP bench), 0 to disable (a headset or a route without echo). In full
 * duplex the guard never applies: capture, speech detection and barge-in run
 * continuously, and echo is the canceller's and detector's concern. */
static double drained_at = -1e9, echo_guard = 0.6;
static ULONG mode = VOICE_AUDIO_HALF;

/* ---- Echo engines (full duplex). An engine turns a capture block into the
 * block that detection sees, given what is being played. "none" passes the
 * capture through: the qualified case of a headset or any route without an
 * acoustic echo path. A canceller (SpeexDSP, AEC3) plugs in here with its
 * render reference and delay estimate, without changing the detector or the
 * owner. VoiceEchoEngine selects it; only "none" is built in so far. */
struct EchoEngine {
    const char *name;
    void (*process)(const int16_t *capture, int16_t *output);
};

static void echo_none(const int16_t *capture, int16_t *output)
{
    memcpy(output, capture, sizeof(int16_t) * VOICE_AUDIO_FRAME);
}

static const struct EchoEngine echo_engines[] = {{"none", echo_none}};
static const struct EchoEngine *echo = &echo_engines[0];

/* Barge-in test while audio plays: consecutive speech blocks above a level
 * (experimental settings VoiceBargeBlocks, default 10 = 200 ms, and
 * VoiceBargeLevel, RMS of the cleaned block, default 400). */
static unsigned barge_blocks = 10;
/* Live speech (VoiceMinSpeech, VoiceEndSilence, seconds): an utterance needs
   this much speech before it counts (shorter sounds are noise and the listen
   goes on), and ends after this much silence, so pauses between words do
   not cut it. */
static unsigned min_speech_blocks = 10, end_silence_blocks = 30;
/* VoiceSpeechLevel (RMS, 0 disables): a block counts as speech only above
   it, so faint background sounds the VAD accepts (breath, rustle, a fan
   on an open microphone) neither start an utterance nor interrupt. */
static double speech_level = 400;
/* VoiceInterruptEarly (0/1, default 0): whether speech while a reply is
   still being generated, before any of its audio, interrupts it. Off by
   default: with an open microphone and a long generation, stray sounds
   cancelled replies before they started (owner session, 2026-12-13). */
static int interrupt_early;
static double barge_level = 400;

/* Listen and watch state. */
static struct {
    int active;
    char path[VOICE_AUDIO_PATH];
    unsigned limit_blocks, blocks, seen, gaps, dropped_before, guarded, run;
    ULONG flags;
    int barged;
    unsigned speech_blocks; /* diagnostics: blocks the VAD called speech */
    double peak_rms;        /* and the loudest block */
    unsigned voiced;        /* speech blocks since the candidate onset */
    unsigned quiet;         /* blocks since the last speech after it */
    int candidate;          /* speech started, not yet long enough to count */
    size_t used;
    int complete, onset;
    double last_speech;
    struct VoiceEndpoint endpoint;
    VadInst *vad;
} listen_state;

static struct {
    int active;
    FILE *replay;
    uint64_t next;
} watch_state;

static double now(void)
{
    struct timespec t;
    return clock_gettime(CLOCK_MONOTONIC, &t) ? -1 : t.tv_sec + t.tv_nsec * 1e-9;
}

static IPTR sampler(struct Hook *hook, APTR audio, struct AHIRecordMessage *message)
{
    struct Ring *r = hook->h_Data;
    (void)audio;
    if (message->ahirm_Type != AHIST_S16S || !message->ahirm_Buffer ||
        message->ahirm_Length != VOICE_AUDIO_FRAME) {
        ++r->invalid;
        return 0;
    }
    uint64_t first = r->next_sample;
    r->next_sample += VOICE_AUDIO_FRAME;
    ++r->received;
    if (r->count == ring_slots) {
        ++r->dropped;
        return 0;
    }
    struct Block *block = &r->blocks[(r->head + r->count) % ring_slots];
    const WORD *stereo = message->ahirm_Buffer;
    for (unsigned i = 0; i < VOICE_AUDIO_FRAME; ++i)
        block->samples[i] = ((int32_t)stereo[2 * i] + stereo[2 * i + 1]) / 2;
    block->first = first;
    ++r->count;
    Signal(r->task, r->signal);
    return 0;
}

/* Take back the events the owner replied to. */
static void collect(void)
{
    struct Message *back;
    while ((back = GetMsg(returns))) {
        busy[(struct VoiceAudioEvent *)back - pool] = 0;
        ++free_events;
    }
}

/* An event from the pool, waiting for a returned one when wait is set. */
static struct VoiceAudioEvent *take_event(int wait)
{
    for (;;) {
        collect();
        for (unsigned i = 0; free_events && i < event_pool; ++i)
            if (!busy[i]) {
                struct VoiceAudioEvent *event = &pool[i];
                busy[i] = 1;
                --free_events;
                memset((char *)event + sizeof(event->message), 0,
                       sizeof(*event) - sizeof(event->message));
                event->message.mn_ReplyPort = returns;
                event->message.mn_Length = sizeof(*event);
                return event;
            }
        if (!wait)
            return NULL;
        WaitPort(returns);
    }
}

static void send_event(struct VoiceAudioEvent *event, ULONG type)
{
    event->type = type;
    PutMsg(events, &event->message);
}

static void notify(ULONG type, LONG status)
{
    struct VoiceAudioEvent *event = take_event(1);
    event->status = status;
    send_event(event, type);
}

static void chunk_started(void *context, int restart, const unsigned char *envelope, size_t windows)
{
    (void)context;
    struct VoiceAudioEvent *event = take_event(1);
    event->status = restart;
    event->windows = windows < VOICE_AUDIO_ENVELOPE ? windows : VOICE_AUDIO_ENVELOPE;
    memcpy(event->envelope, envelope, event->windows);
    send_event(event, VOICE_AUDIO_CHUNK);
}

static void drained(int aborted)
{
    struct VoiceAudioEvent *event = take_event(1);
    event->status = aborted;
    event->played_bytes = playback.played_bytes;
    event->chunks = playback.chunks;
    event->underruns = playback.underruns;
    send_event(event, VOICE_AUDIO_DRAINED);
    playback.played_bytes = 0;
    playback.chunks = 0;
    playback.underruns = 0;
    printf("voice_audio_playback seconds=%.2f capture_blocks=%u capture_peak=%.0f listening=%d\n",
           now() - playing_since, playing_blocks, playing_peak, listen_state.active);
    fflush(stdout);
    playing_blocks = 0;
    playing_peak = 0;
    playback_active = 0;
    drained_at = now();
}

/* ---- Listen: one utterance, as dialogue-capture did. ---- */

static void listen_finish(ULONG type, LONG status)
{
    if (type == VOICE_AUDIO_UTTERANCE) {
        FILE *output = fopen(listen_state.path, "wb");
        int ok = output && fwrite(utterance, sizeof(*utterance), listen_state.used, output) ==
                 listen_state.used;
        if (output)
            ok = fclose(output) == 0 && ok;
        char path[VOICE_AUDIO_PATH + 16];
        snprintf(path, sizeof(path), "%s.endpoint", listen_state.path);
        FILE *endpoint = ok ? fopen(path, "w") : NULL;
        if (endpoint) {
            fprintf(endpoint, "speech_end=%.6f\n", listen_state.last_speech);
            fclose(endpoint);
        }
        if (!ok)
            type = VOICE_AUDIO_FAILED;
    }
    /* The per-turn capture trace that dialogue-capture printed as ahi_stop. */
    printf("voice_audio_listen=%s blocks=%u gaps=%u dropped=%u guarded=%u barged=%d samples=%lu "
           "speech_blocks=%u peak_rms=%.0f\n",
           type == VOICE_AUDIO_UTTERANCE ? "utterance" : type == VOICE_AUDIO_SILENCE
               ? (status ? "cancelled" : "silence") : "failed",
           listen_state.seen, listen_state.gaps, ring.dropped - listen_state.dropped_before,
           listen_state.guarded, listen_state.barged, (unsigned long)listen_state.used,
           listen_state.speech_blocks, listen_state.peak_rms);
    fflush(stdout);
    struct VoiceAudioEvent *event = take_event(1);
    event->status = status;
    event->samples = listen_state.used;
    event->speech_end = listen_state.last_speech;
    send_event(event, type);
    listen_state.active = 0;
}

static int listen_begin(const struct VoiceAudioCommand *command)
{
    if (listen_state.vad)
        WebRtcVad_Free(listen_state.vad);
    memset(&listen_state, 0, sizeof(listen_state));
    listen_state.vad = WebRtcVad_Create();
    if (!listen_state.vad || WebRtcVad_Init(listen_state.vad) ||
        WebRtcVad_set_mode(listen_state.vad, 1))
        return 0;
    snprintf(listen_state.path, sizeof(listen_state.path), "%s", command->path);
    listen_state.flags = mode == VOICE_AUDIO_FULL ? command->flags : 0;
    reply_pending = (listen_state.flags & VOICE_AUDIO_THROUGH) != 0;
    remove(listen_state.path);
    listen_state.limit_blocks = (command->value > 0 && command->value <= 60 ? command->value
                                                                            : default_wait) * 50;
    listen_state.dropped_before = ring.dropped;
    listen_state.active = 1;
    return 1;
}

/* One block into the listen state. Returns 1 when the listen ended. */
static int listen_block(const int16_t *samples, uint64_t first, uint32_t generation)
{
    struct VoicePcm pcm = {samples, VOICE_AUDIO_FRAME, VOICE_AUDIO_RATE, generation, first};
    enum Event event = voice_endpoint_block(&listen_state.endpoint, &pcm);
    if (event == INVALID) {
        listen_finish(VOICE_AUDIO_FAILED, 0);
        return 1;
    }
    ++listen_state.seen;
    if (event == GAP) {
        ++listen_state.gaps;
        listen_state.used = 0;
        listen_state.run = 0;
        WebRtcVad_Init(listen_state.vad);
        WebRtcVad_set_mode(listen_state.vad, 1);
        return 0;
    }
    int speech = WebRtcVad_Process(listen_state.vad, VOICE_AUDIO_RATE, samples, VOICE_AUDIO_FRAME);
    if (speech < 0) {
        listen_finish(VOICE_AUDIO_FAILED, 0);
        return 1;
    }
    {
        double energy = 0;
        for (unsigned i = 0; i < VOICE_AUDIO_FRAME; ++i)
            energy += (double)samples[i] * samples[i];
        double rms = sqrt(energy / VOICE_AUDIO_FRAME);
        if (rms > listen_state.peak_rms)
            listen_state.peak_rms = rms;
        if (rms < speech_level)
            speech = 0;
        listen_state.speech_blocks += speech != 0;
    }
    /* Through playback, speech must pass the barge-in test before it counts;
       the endpoint does not run, so a short sound never ends the listen. */
    if ((listen_state.flags & VOICE_AUDIO_THROUGH) && playback_active && !listen_state.onset) {
        double energy = 0;
        for (unsigned i = 0; i < VOICE_AUDIO_FRAME; ++i)
            energy += (double)samples[i] * samples[i];
        int loud = speech && energy / VOICE_AUDIO_FRAME >= barge_level * barge_level;
        listen_state.run = loud ? listen_state.run + 1 : 0;
        /* Keep the pre-roll plus the run, so the person's first words stay. */
        if (listen_state.used + VOICE_AUDIO_FRAME <= max_utterance) {
            memcpy(utterance + listen_state.used, samples, sizeof(int16_t) * VOICE_AUDIO_FRAME);
            listen_state.used += VOICE_AUDIO_FRAME;
        }
        size_t keep = preroll + listen_state.run * VOICE_AUDIO_FRAME;
        if (listen_state.used > keep) {
            memmove(utterance, utterance + listen_state.used - keep, keep * sizeof(int16_t));
            listen_state.used = keep;
        }
        if (listen_state.run < barge_blocks)
            return 0;
        /* Barge-in: stop the reply now, then continue as an onset. */
        voice_playback_abort(&playback);
        voice_playback_hold(&playback, 0);
        reply_pending = 0;
        struct VoiceAudioEvent *barge = take_event(1);
        barge->played_bytes = playback.played_bytes;
        barge->samples = listen_state.used;
        send_event(barge, VOICE_AUDIO_BARGE_IN);
        drained(1);
        printf("voice_audio_barge=1 run=%u played_bytes=%lu\n", listen_state.run,
               (unsigned long)barge->played_bytes);
        fflush(stdout);
        listen_state.barged = 1;
        listen_state.onset = 1;
        notify(VOICE_AUDIO_ONSET, 1);
        voice_endpoint_decide(&listen_state.endpoint, 1);
        listen_state.last_speech = now();
        return 0;
    }
    if (speech)
        listen_state.last_speech = now();
    event = voice_endpoint_decide(&listen_state.endpoint, speech);
    /* While the reply is generated and nothing plays yet, a THROUGH listen
       only starts an utterance when early interruption is enabled. */
    if (reply_pending && !playback_active && !interrupt_early && !listen_state.onset) {
        listen_state.candidate = 0;
        listen_state.voiced = 0;
        listen_state.quiet = 0;
        if (listen_state.used > preroll) {
            memmove(utterance, utterance + listen_state.used - preroll, preroll * sizeof(int16_t));
            listen_state.used = preroll;
        }
        return 0;
    }
    if (event == ONSET && !listen_state.onset)
        listen_state.candidate = 1;
    if (listen_state.candidate || listen_state.onset) {
        listen_state.voiced += speech != 0;
        listen_state.quiet = speech ? 0 : listen_state.quiet + 1;
    }
    /* Enough speech: the onset counts (and only now interrupts a reply). */
    if (listen_state.candidate && listen_state.voiced >= min_speech_blocks) {
        listen_state.candidate = 0;
        listen_state.onset = 1;
        notify(VOICE_AUDIO_ONSET, 0);
    }
    int full = listen_state.used + VOICE_AUDIO_FRAME > max_utterance;
    if (!full) {
        memcpy(utterance + listen_state.used, samples, sizeof(int16_t) * VOICE_AUDIO_FRAME);
        listen_state.used += VOICE_AUDIO_FRAME;
    }
    if ((full && listen_state.onset) ||
        (listen_state.onset && listen_state.quiet >= end_silence_blocks)) {
        listen_finish(VOICE_AUDIO_UTTERANCE, 0);
        return 1;
    }
    /* A short sound that never became speech: noise; keep listening. */
    if (listen_state.candidate && listen_state.quiet >= end_silence_blocks) {
        listen_state.candidate = 0;
        listen_state.voiced = 0;
        listen_state.quiet = 0;
    }
    /* Before the onset keep only the pre-roll (and any candidate speech). */
    if (!listen_state.candidate && !listen_state.onset && listen_state.used > preroll) {
        memmove(utterance, utterance + listen_state.used - preroll, preroll * sizeof(int16_t));
        listen_state.used = preroll;
    }
    if (!listen_state.onset && !playback_active && !reply_pending && ++listen_state.blocks >= listen_state.limit_blocks) {
        listen_finish(VOICE_AUDIO_SILENCE, 0);
        return 1;
    }
    return 0;
}

static void listen_replay(const char *path)
{
    FILE *input = fopen(path, "rb");
    if (!input) {
        listen_finish(VOICE_AUDIO_FAILED, 0);
        return;
    }
    int16_t frame[VOICE_AUDIO_FRAME];
    uint64_t first = 0;
    int ended = 0;
    while (!ended && fread(frame, sizeof(frame), 1, input) == 1) {
        ended = listen_block(frame, first, 1);
        first += VOICE_AUDIO_FRAME;
    }
    fclose(input);
    if (!ended)
        listen_finish(listen_state.onset ? VOICE_AUDIO_UTTERANCE : VOICE_AUDIO_SILENCE, 0);
    notify(VOICE_AUDIO_REPLAY_END, 0);
}

/* ---- Watch: blocks to the owner. ---- */

static void watch_block(const int16_t *samples, uint64_t first, uint32_t generation)
{
    struct VoiceAudioEvent *event = take_event(0);
    if (!event)
        return; /* dropped: the owner sees the gap in first_sample */
    memcpy(event->block, samples, sizeof(event->block));
    event->first_sample = first;
    event->generation = generation;
    send_event(event, VOICE_AUDIO_BLOCK);
}

/* Replay: one block per returned event, so a file plays at the owner's pace. */
static void watch_replay_step(void)
{
    struct VoiceAudioEvent *event;
    while (watch_state.replay && (event = take_event(0))) {
        if (fread(event->block, sizeof(event->block), 1, watch_state.replay) != 1) {
            fclose(watch_state.replay);
            watch_state.replay = NULL;
            watch_state.active = 0;
            send_event(event, VOICE_AUDIO_REPLAY_END);
            return;
        }
        event->first_sample = watch_state.next;
        event->generation = 1;
        watch_state.next += VOICE_AUDIO_FRAME;
        send_event(event, VOICE_AUDIO_BLOCK);
    }
}

static void cancel(void)
{
    if (listen_state.active)
        listen_finish(VOICE_AUDIO_SILENCE, 1); /* status 1: cancelled */
    if (watch_state.replay)
        fclose(watch_state.replay);
    memset(&watch_state, 0, sizeof(watch_state));
}

/* ---- Commands. ---- */

static int command(struct VoiceAudioCommand *c)
{
    c->result = 1;
    switch (c->type) {
    case VOICE_AUDIO_LISTEN:
        cancel();
        if (!listen_begin(c))
            c->result = 0;
        else if (*c->replay) {
            ReplyMsg(&c->message);
            listen_replay(c->replay);
            return 1;
        }
        break;
    case VOICE_AUDIO_WATCH:
        cancel();
        watch_state.active = 1;
        if (*c->replay) {
            watch_state.replay = fopen(c->replay, "rb");
            c->result = watch_state.replay != NULL;
            watch_state.active = c->result;
        }
        break;
    case VOICE_AUDIO_CANCEL:
        cancel();
        break;
    case VOICE_AUDIO_QUEUE:
        if (!playback_open || c->playback_rate != playback.rate) {
            if (playback_open)
                voice_playback_close(&playback);
            playback_open = voice_playback_open(&playback, c->playback_rate, playback_limit,
                                                chunk_started, NULL);
        }
        c->result = playback_open &&
                    voice_playback_queue(&playback, c->pcm, c->samples, c->envelope, c->windows);
        if (c->result && !playback_active) {
            playing_since = now();
            playing_blocks = 0;
            playing_peak = 0;
        }
        playback_active |= c->result;
        break;
    case VOICE_AUDIO_REPLY_DONE:
        reply_pending = 0;
        break;
    case VOICE_AUDIO_HOLD:
        if (playback_open)
            voice_playback_hold(&playback, c->value);
        break;
    case VOICE_AUDIO_ABORT:
        /* Always answered with DRAINED, so the owner can wait for it. */
        reply_pending = 0;
        if (playback_open) {
            voice_playback_abort(&playback);
            voice_playback_hold(&playback, 0);
        }
        drained(1);
        break;
    case VOICE_AUDIO_MODE:
        c->result = c->value == VOICE_AUDIO_HALF || c->value == VOICE_AUDIO_FULL;
        if (c->result) {
            mode = (ULONG)c->value;
            printf("voice_audio_mode=%s echo=%s barge_blocks=%u barge_level=%.0f\n",
                   mode == VOICE_AUDIO_FULL ? "full" : "half", echo->name, barge_blocks, barge_level);
            fflush(stdout);
        }
        break;
    case VOICE_AUDIO_QUIT:
        return 0;
    default:
        c->result = 0;
        break;
    }
    ReplyMsg(&c->message);
    return 1;
}

static void serve(void)
{
    ULONG wait = ring.signal | (1UL << control->mp_SigBit) | (1UL << returns->mp_SigBit) |
                 SIGBREAKF_CTRL_C;
    for (;;) {
        ULONG got = Wait(wait | (playback_open ? voice_playback_signal(&playback) : 0));
        if (got & SIGBREAKF_CTRL_C)
            return;
        /* Capture first: it is the time-critical input. */
        for (;;) {
            struct Block block;
            Forbid();
            unsigned count = ring.count;
            if (count) {
                block = ring.blocks[ring.head];
                ring.head = (ring.head + 1) % ring_slots;
                --ring.count;
            }
            Permit();
            if (!count)
                break;
            if (playback_active) {
                double energy = 0;
                for (unsigned i = 0; i < VOICE_AUDIO_FRAME; ++i)
                    energy += (double)block.samples[i] * block.samples[i];
                if (sqrt(energy / VOICE_AUDIO_FRAME) > playing_peak)
                    playing_peak = sqrt(energy / VOICE_AUDIO_FRAME);
                ++playing_blocks;
            }
            if (mode == VOICE_AUDIO_FULL) {
                int16_t cleaned[VOICE_AUDIO_FRAME];
                echo->process(block.samples, cleaned);
                memcpy(block.samples, cleaned, sizeof(cleaned));
            }
            if (listen_state.active && mode == VOICE_AUDIO_HALF && echo_guard > 0 &&
                now() - drained_at < echo_guard)
                ++listen_state.guarded; /* a gap for the endpoint, which resets */
            else if (listen_state.active)
                listen_block(block.samples, block.first, 1);
            else if (watch_state.active && !watch_state.replay)
                watch_block(block.samples, block.first, 1);
        }
        if (playback_open && playback_active && !voice_playback_poll(&playback) && !playback.held)
            drained(playback.failed);
        if (watch_state.replay)
            watch_replay_step();
        struct VoiceAudioCommand *c;
        while ((c = (struct VoiceAudioCommand *)GetMsg(control)))
            if (!command(c)) {
                ReplyMsg(&c->message);
                return;
            }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 20;
    events = FindPort((CONST_STRPTR)argv[1]);
    control = CreateMsgPort();
    returns = CreateMsgPort();
    if (!events || !control || !returns)
        return 20;
    SetTaskPri(FindTask(NULL), audio_priority);
    const char *engine = getenv("VoiceEchoEngine");
    for (unsigned i = 0; engine && i < sizeof(echo_engines) / sizeof(*echo_engines); ++i)
        if (!strcmp(engine, echo_engines[i].name))
            echo = &echo_engines[i];
    const char *blocks = getenv("VoiceBargeBlocks"), *level = getenv("VoiceBargeLevel");
    if (blocks && atoi(blocks) >= 1 && atoi(blocks) <= 100)
        barge_blocks = (unsigned)atoi(blocks);
    if (level && atof(level) >= 0 && atof(level) <= 30000)
        barge_level = atof(level);
    const char *min_speech = getenv("VoiceMinSpeech"), *end_silence = getenv("VoiceEndSilence"),
               *level_floor = getenv("VoiceSpeechLevel");
    const char *early = getenv("VoiceInterruptEarly");
    interrupt_early = early && atoi(early) != 0;
    if (level_floor && atof(level_floor) >= 0)
        speech_level = atof(level_floor);
    if (min_speech && atof(min_speech) >= 0)
        min_speech_blocks = (unsigned)(atof(min_speech) * 50);
    if (end_silence && atof(end_silence) > 0)
        end_silence_blocks = (unsigned)(atof(end_silence) * 50);
    const char *guard = getenv("VoiceEchoGuard");
    if (guard) {
        char *end;
        double value = strtod(guard, &end);
        if (end != guard && value >= 0 && value <= 5)
            echo_guard = value;
    }
    ring.task = FindTask(NULL);
    BYTE bit = AllocSignal(-1);
    ring.signal = bit >= 0 ? 1UL << bit : 0;

    /* Capture: AHI audio control with a record hook at 16 kHz. */
    struct MsgPort *ahi_port = CreateMsgPort();
    struct AHIRequest *ahi = ahi_port ? (struct AHIRequest *)CreateIORequest(ahi_port, sizeof(*ahi))
                                      : NULL;
    struct AHIAudioCtrl *audio = NULL;
    struct Hook hook = {.h_Entry = (HOOKFUNC)sampler, .h_Data = &ring};
    LONG status = 1;
    if (ring.signal && ahi) {
        ahi->ahir_Version = 4;
        if (!OpenDevice((CONST_STRPTR)AHINAME, AHI_NO_UNIT, (struct IORequest *)ahi, 0)) {
            AHIBase = (struct Library *)ahi->ahir_Std.io_Device;
            audio = AHI_AllocAudio(AHIA_AudioID, 0x00420002, AHIA_MixFreq, VOICE_AUDIO_RATE,
                                   AHIA_Channels, 1, AHIA_Sounds, 1, AHIA_RecordFunc, (IPTR)&hook,
                                   TAG_DONE);
            ULONG actual = 0;
            if (audio)
                AHI_ControlAudio(audio, AHIC_MixFreq_Query, (IPTR)&actual, TAG_DONE);
            if (audio && actual == VOICE_AUDIO_RATE &&
                !AHI_ControlAudio(audio, AHIC_Record, TRUE, TAG_DONE))
                status = 0;
            printf("voice_audio capture_rate=%lu status=%ld priority=%d echo_guard=%.2f\n",
                   (unsigned long)actual, (long)status, audio_priority, echo_guard);
            fflush(stdout);
        }
    }
    struct VoiceAudioEvent *ready = take_event(1);
    ready->status = status;
    ready->control = control;
    send_event(ready, VOICE_AUDIO_READY);
    if (!status)
        serve();

    cancel();
    if (listen_state.vad)
        WebRtcVad_Free(listen_state.vad);
    if (playback_open)
        voice_playback_close(&playback);
    if (audio) {
        AHI_ControlAudio(audio, AHIC_Record, FALSE, TAG_DONE);
        Delay(3);
        AHI_FreeAudio(audio);
    }
    if (AHIBase)
        CloseDevice((struct IORequest *)ahi);
    if (ahi)
        DeleteIORequest((struct IORequest *)ahi);
    if (ahi_port)
        DeleteMsgPort(ahi_port);
    printf("voice_audio received=%u dropped=%u invalid=%u\n", ring.received, ring.dropped,
           ring.invalid);
    fflush(stdout);
    /* Every event must be back before the ports go. */
    while (collect(), free_events < event_pool)
        WaitPort(returns);
    struct VoiceAudioEvent *last = take_event(1);
    last->status = 0;
    send_event(last, VOICE_AUDIO_EXIT);
    /* The owner replies to EXIT; then nothing refers to our ports. */
    while (collect(), free_events < event_pool)
        WaitPort(returns);
    struct Message *message;
    while ((message = GetMsg(control)))
        ReplyMsg(message);
    DeleteMsgPort(control);
    DeleteMsgPort(returns);
    if (bit >= 0)
        FreeSignal(bit);
    return 0;
}
