/* Dialogue worker. Owns the language Model, Session and Context and the
 * conversation history above inference.library, and runs capture, STT and
 * synthesis in its own process. In spoken mode the STT and Piper sessions
 * stay resident when memory allows (voice-sessions.c); otherwise, and for
 * another STT model, the jvscribe-library and piper-pcm helpers load them
 * per turn. Clients drive it through the
 * protocol in voice-worker.h.
 *
 * Usage: voice-worker EVENT-PORT MODEL [--chatml|--speak]
 */
#include "voice-worker.h"
#include "voice-sessions.h"
#include "voice-playback.h"
#include "voice-segmenter.h"
#include "voice-audio-client.h"
#include "voice-wake.h"

#include <devices/ahi.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Replies of up to 64 tokens: 32 cut longer answers mid-word. */
/* History holds up to 8 turns; the context size decides how many fit (the
 * oldest are dropped when the prompt does not). 4 dropped a name given five
 * turns earlier while the 512-position context still had room. */
enum { turn_limit = 8, token_limit = 64, event_pool = 8 };
struct Library *InferenceBase;

static struct MsgPort *events, *control, *returns;
static struct VoiceEvent *pool[event_pool];
static unsigned free_events;
static ULONG generation;
static int stop_requested, chatml, spoken;
static ULONG helper_stack;
static const char default_stt[] = "SYS:Voice/jvscribe.ort";
/* Speech model slots, see voice-sessions.h. A slot whose files are absent
 * stays unused and the per-turn helpers serve that stage. */
static struct VoiceSlot stt, tts;
static struct VoiceSlot *slots[] = {&tts, &stt, NULL};
static int stt_slot, tts_slot, residency = 1;

/* Acquire a slot for one operation; without residency it is released after. */
static LONG use_slot(struct VoiceSlot *slot)
{
    LONG status = voice_slot_acquire(slot, residency ? slots : NULL);
    if (status == INF_OK && !residency)
        slot->resident = 0;
    return status;
}

struct Turn {
    char user[VOICE_LINE], reply[VOICE_TEXT];
};
static struct Turn history[turn_limit];
static size_t count;
static unsigned attempt;

static double wall_seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return -1;
    return now.tv_sec + now.tv_nsec * 1e-9;
}

/* Latency marks of the current turn, on the monotonic clock shared with the
 * helpers. The reference is the end of speech for a spoken turn (the last
 * block the VAD classified as speech) and the command's arrival for a typed
 * one. Each turn ends with one summary line, relative to the reference;
 * tests/voice/latency_report.py tabulates them. */
enum { mark_limit = 24 };
static struct { const char *name; double at; } marks[mark_limit];
static unsigned mark_count;
static double speech_end;

static void mark(const char *name);

/* Record a mark only the first time in a turn: with streaming, the first
 * segment is the one on the path to the first audio. */
static void mark_once(const char *name)
{
    for (unsigned i = 0; i < mark_count; ++i)
        if (!strcmp(marks[i].name, name))
            return;
    mark(name);
}

static void mark(const char *name)
{
    if (mark_count < mark_limit) {
        marks[mark_count].name = name;
        marks[mark_count].at = wall_seconds();
        ++mark_count;
    }
}

static void latency_summary(void)
{
    if (!mark_count)
        return;
    double reference = speech_end > 0 ? speech_end : marks[0].at;
    printf("latency reference=%s", speech_end > 0 ? "speech_end" : "command");
    for (unsigned i = 0; i < mark_count; ++i)
        printf(" %s=%.3f", marks[i].name, marks[i].at - reference);
    putchar('\n');
    fflush(stdout);
    mark_count = 0;
    speech_end = 0;
}

/* A stop is pending when Ctrl-C arrived or a stop or quit command waits in
 * the control port. Helpers may consume Ctrl-C, so the port decides. */
static int stopping(void)
{
    if (stop_requested)
        return 1;
    if (SetSignal(0, 0) & SIGBREAKF_CTRL_C)
        stop_requested = 1;
    Forbid();
    for (struct Node *node = control->mp_MsgList.lh_Head; node->ln_Succ; node = node->ln_Succ) {
        ULONG type = ((struct VoiceCommand *)node)->type;
        if (type == VOICE_STOP || type == VOICE_QUIT)
            stop_requested = 1;
    }
    Permit();
    return stop_requested;
}

static void collect_events(void)
{
    struct Message *message;
    while ((message = GetMsg(returns)))
        pool[free_events++] = (struct VoiceEvent *)message;
}

/* Emit an event whose text is a byte payload of the given length. */
static void emit_bytes(ULONG type, LONG status, ULONG stage, const char *data, size_t length)
{
    fflush(stdout);
    collect_events();
    while (!free_events) {
        WaitPort(returns);
        collect_events();
    }
    struct VoiceEvent *event = pool[--free_events];
    event->type = type;
    event->generation = generation;
    event->status = status;
    event->stage = stage;
    event->control = control;
    if (length > sizeof(event->text))
        length = sizeof(event->text);
    memcpy(event->text, data, length);
    if (length < sizeof(event->text))
        event->text[length] = 0;
    PutMsg(events, &event->message);
}

static void emit(ULONG type, LONG status, ULONG stage, const char *text)
{
    if (!text)
        text = "";
    size_t length = strlen(text);
    /* Text longer than the event is truncated; emit_bytes adds the terminator. */
    emit_bytes(type, status, stage, text, length < VOICE_TEXT ? length : VOICE_TEXT - 1);
}

static void enter(ULONG stage)
{
    emit(VOICE_STATE, 0, stage, NULL);
}

/* Run a C: helper in this process, as the Shell does, so a stop reaches it
 * through Ctrl-C. Returns the helper's return code, or -1. */
static LONG run_helper(const char *program, const char *arguments, BPTR output)
{
    double loading = wall_seconds();
    BPTR segment = LoadSeg((CONST_STRPTR)program);
    if (!segment)
        return -1;
    loading = wall_seconds() - loading;
    char line[512];
    int length = snprintf(line, sizeof(line), "%s\n", arguments);
    BPTR input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    LONG result = -1;
    if (input && length > 0 && (size_t)length < sizeof(line)) {
        char name[64];
        GetProgramName((STRPTR)name, sizeof(name));
        SetProgramName(FilePart((CONST_STRPTR)program));
        BPTR old_input = SelectInput(input);
        BPTR old_output = output ? SelectOutput(output) : BNULL;
        fflush(stdout);
        double running = wall_seconds();
        result = RunCommand(segment, helper_stack, (STRPTR)line, length);
        running = wall_seconds() - running;
        printf("helper=%s loadseg_seconds=%.3f run_seconds=%.3f\n", FilePart((CONST_STRPTR)program),
               loading, running);
        if (output)
            SelectOutput(old_output);
        SelectInput(old_input);
        SetProgramName((CONST_STRPTR)name);
    }
    if (input)
        Close(input);
    UnLoadSeg(segment);
    return result;
}

static int same_request(struct InfRequestID a, struct InfRequestID b)
{
    return a.slot == b.slot && a.generation == b.generation;
}

struct Speaker;
static void speaker_text(struct Speaker *speaker, const char *reply, size_t length, int final);
static int interrupted(void);
static ULONG speaker_signal(const struct Speaker *speaker);
static void speaker_poll(struct Speaker *speaker);

/* With a speaker, each piece of text is offered to it as it arrives, and its
 * playback completions are served while generation continues. */
static LONG generate(struct InfContext *context, struct InfSession *session,
                     const char *prompt, char *reply, ULONG *tokens, struct Speaker *speaker)
{
    struct InfRequestID id;
    struct InfGenerationOptions options = {
        {chatml ? sizeof(options) : sizeof(options.base), prompt, strlen(prompt), token_limit},
        chatml ? INF_GENERATION_PARSE_SPECIAL : 0
    };
    LONG status = InfSubmitGenerationA(context, session, &options.base, &id);
    if (status != INF_OK)
        return status;
    puts("generation_submitted");
    fflush(stdout);
    mark("llm_submitted");

    ULONG length = 0, sequence = 0, final_sequence = 0;
    int terminal = 0, valid = 1, canceled = 0;
    struct InfAsyncStatus completion;
    ULONG signal = InfCompletionSignal(context);
    while (!terminal || sequence < final_sequence) {
        if (!canceled && (stopping() || interrupted())) {
            InfCancel(context, &id);
            canceled = 1;
        }
        char piece[VOICE_TEXT];
        struct InfPartial partial;
        LONG next = InfGetPartial(context, &id, &partial, piece, sizeof(piece));
        if (next == INF_OK) {
            if (partial.type != INF_PARTIAL_UTF8_BYTES || partial.sequence != sequence + 1 ||
                partial.bytes >= VOICE_TEXT - length || memchr(piece, 0, partial.bytes)) {
                valid = 0;
                InfCancel(context, &id);
            } else if (valid) {
                if (!length)
                    mark("llm_first_token");
                memcpy(reply + length, piece, partial.bytes);
                length += partial.bytes;
                if (speaker)
                    speaker_text(speaker, reply, length, 0);
            }
            if (InfAckPartial(context, &id, partial.sequence) != INF_OK)
                return INF_EXECUTION_FAILED;
            sequence = partial.sequence;
        } else if (next != INF_EMPTY) {
            return next;
        }
        if (!terminal) {
            LONG result = InfGetCompletion(context, &completion);
            if (result == INF_OK) {
                if (!same_request(id, completion.id) ||
                    InfGetLastSequence(context, &id, &final_sequence) != INF_OK)
                    return INF_EXECUTION_FAILED;
                terminal = 1;
            } else if (result != INF_EMPTY) {
                return result;
            }
        }
        if (next == INF_EMPTY && (!terminal || sequence < final_sequence) &&
            (Wait(signal | SIGBREAKF_CTRL_C | speaker_signal(speaker)) & SIGBREAKF_CTRL_C))
            stop_requested = 1;
        speaker_poll(speaker);
    }
    mark("llm_done");
    if (InfAckCompletion(context, &id) != INF_OK || InfReleaseRequest(context, &id) != INF_OK)
        return INF_EXECUTION_FAILED;
    *tokens = sequence;
    reply[length] = 0;
    return stopping() || canceled ? INF_CANCELED : valid ? completion.status : INF_EXECUTION_FAILED;
}

static int append(char *prompt, size_t capacity, size_t *used, const char *format,
                  const char *user, const char *reply)
{
    int written = snprintf(prompt + *used, capacity - *used, format, user, reply);
    if (written < 0 || (size_t)written >= capacity - *used)
        return 0;
    *used += written;
    return 1;
}

static int make_prompt(char *prompt, size_t capacity, const struct Turn *turns,
                       size_t turn_count, const char *line, int captured)
{
    /* One instruction for typed and spoken turns: a prompt that changes
       between turns invalidates the whole KV prefix (the first spoken turn
       after typed ones recomputed the full history, 14 s on Qwen 1.5B). */
    (void)captured;
    const char *instruction = chatml
        ? "<|im_start|>system\nVocê é um assistente brasileiro. Fale com a pessoa usando você "
          "e responda em uma frase breve.<|im_end|>\n"
        : "Diálogo em português. O assistente responde de forma breve.\n";
    const char *turn_format = chatml
        ? "<|im_start|>user\n%s<|im_end|>\n<|im_start|>assistant\n%s<|im_end|>\n"
        : "Usuário: %s\nAssistente: %s\n";
    const char *request_format = chatml
        ? "<|im_start|>user\n%s<|im_end|>\n<|im_start|>assistant\n%s"
        : "Usuário: %s\nAssistente:%s";
    strcpy(prompt, instruction);
    size_t used = strlen(instruction);
    for (size_t i = 0; i < turn_count; ++i)
        if (!append(prompt, capacity, &used, turn_format, turns[i].user, turns[i].reply))
            return 0;
    return append(prompt, capacity, &used, request_format, line, "");
}

/* Helpers exchange bounded files in a private RAM directory. */
static int speak(const char *reply, double turn_start, int trace)
{
    const char *phonemizer = getenv("VOICE_PHONEMIZER");
    if (!phonemizer)
        phonemizer = "C:piper-phonemize";
    if (!*phonemizer || strlen(phonemizer) > 100 ||
        phonemizer[strspn(phonemizer,
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.:/")])
        return 0;
    char dir[64], path[96], arguments[384];
    snprintf(dir, sizeof(dir), "RAM:voice-%p", (void *)FindTask(NULL));
    BPTR lock = CreateDir((CONST_STRPTR)dir);
    if (!lock)
        return 0;
    UnLock(lock);
    snprintf(path, sizeof(path), "%s/text", dir);
    FILE *file = fopen(path, "wb");
    int ok = file != NULL;
    if (file) {
        ok = fputs(reply, file) >= 0;
        ok = fclose(file) == 0 && ok;
    }
    double stage_start = wall_seconds();
    mark("phonemize_start");
    if (ok && !stopping()) {
        enter(VOICE_PHONEMIZING);
        snprintf(arguments, sizeof(arguments), "SYS:Voice SYS:Voice/faber.map %s/text %s/reply",
                 dir, dir);
        ok = run_helper(phonemizer, arguments, BNULL) == 0;
    }
    if (trace)
        printf("phonemize_seconds=%.6f\n", wall_seconds() - stage_start);
    stage_start = wall_seconds();
    mark("synthesis_start");
    static int16_t pcm[22050 * 20];
    size_t bytes = 0;
    unsigned long pieces = 0;
    if (ok && !stopping()) {
        enter(VOICE_SYNTHESIZING);
        if (tts_slot) {
            snprintf(path, sizeof(path), "%s/reply.count", dir);
            file = fopen(path, "r");
            ok = file && fscanf(file, "%lu", &pieces) == 1 && pieces && pieces <= 64;
            if (file)
                fclose(file);
            size_t samples = 0;
            ok = ok && use_slot(&tts) == INF_OK;
            for (unsigned long i = 1; ok && i <= pieces && !stopping(); ++i) {
                snprintf(path, sizeof(path), "%s/reply-%lu.in", dir, i);
                size_t added = voice_tts_render(&tts, path, pcm + samples,
                                                sizeof(pcm) / sizeof(*pcm) - samples);
                ok = added != 0;
                samples += added;
            }
            voice_slot_done(&tts);
            bytes = samples * sizeof(*pcm);
        } else {
            snprintf(arguments, sizeof(arguments), "SYS:Voice/faber.ort --join-shared %s/reply %s/audio",
                     dir, dir);
            ok = run_helper("C:piper-pcm", arguments, BNULL) == 0;
        }
    }
    if (trace)
        printf("synthesis_seconds=%.6f\n", wall_seconds() - stage_start);
    mark("synthesis_done");
    snprintf(path, sizeof(path), "%s/audio", dir);
    if (ok && !stopping() && !tts_slot) {
        file = fopen(path, "rb");
        if (file) {
            bytes = fread(pcm, 1, sizeof(pcm), file);
            ok = bytes && bytes % 2 == 0 && fgetc(file) == EOF && !ferror(file);
            fclose(file);
        } else {
            ok = 0;
        }
    }
    if (ok && !stopping()) {
        /* The playback envelope, for a client that shows the voice: mean
           absolute amplitude per 20 ms window. The buffer holds at most
           20 s, which fits the event text. */
        enum { WINDOW = 22050 / 50 };
        size_t samples = bytes / 2, windows = (samples + WINDOW - 1) / WINDOW;
        char levels[VOICE_TEXT];
        if (windows > sizeof(levels))
            windows = sizeof(levels);
        for (size_t w = 0; w < windows; ++w) {
            size_t first = w * WINDOW, last = first + WINDOW < samples ? first + WINDOW : samples;
            unsigned long sum = 0;
            for (size_t s = first; s < last; ++s)
                sum += (unsigned long)(pcm[s] < 0 ? -(long)pcm[s] : pcm[s]);
            unsigned long mean = last > first ? sum / (last - first) : 0;
            levels[w] = (char)(unsigned char)(mean * 255 / 32768);
        }
        emit_bytes(VOICE_ENVELOPE, (LONG)windows, 1000 / 50, levels, windows);
    }
    if (ok && !stopping()) {
        struct MsgPort *port = CreateMsgPort();
        struct AHIRequest *request = port ?
            (struct AHIRequest *)CreateIORequest(port, sizeof(*request)) : NULL;
        ok = 0;
        if (request) {
            struct IORequest *io = (struct IORequest *)request;
            request->ahir_Version = 4;
            if (!OpenDevice((CONST_STRPTR)AHINAME, 0, io, 0)) {
                request->ahir_Std.io_Command = CMD_WRITE;
                request->ahir_Std.io_Data = pcm;
                request->ahir_Std.io_Length = bytes;
                request->ahir_Frequency = 22050;
                request->ahir_Type = AHIST_M16S;
                request->ahir_Volume = 0x10000;
                request->ahir_Position = 0x8000;
                double submitted = wall_seconds();
                if (!stopping()) {
                    enter(VOICE_PLAYING);
                    mark("audio_submitted");
                    SendIO(io);
                    printf("audio_submit_wall_seconds=%.6f guest_free=%lu\n",
                           submitted - turn_start, (unsigned long)AvailMem(MEMF_ANY));
                    fflush(stdout);
                    ULONG signal = 1UL << port->mp_SigBit;
                    while (!CheckIO(io)) {
                        if ((Wait(signal | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) || stopping()) {
                            stop_requested = 1;
                            if (!CheckIO(io))
                                AbortIO(io);
                            break;
                        }
                    }
                    LONG status = WaitIO(io);
                    mark("playback_done");
                    printf("ahi_playback=%ld bytes=%lu\n", (long)status,
                           (unsigned long)request->ahir_Std.io_Actual);
                    fflush(stdout);
                    if (trace)
                        printf("playback_seconds=%.6f\n", wall_seconds() - submitted);
                    ok = !status && request->ahir_Std.io_Actual == bytes;
                }
                CloseDevice(io);
                puts("ahi_closed=pass");
                fflush(stdout);
            }
            DeleteIORequest(io);
        }
        if (port)
            DeleteMsgPort(port);
    }
    /* Numbered outputs are contiguous even if the phonemizer fails mid-job. */
    for (unsigned i = 1;; ++i) {
        snprintf(path, sizeof(path), "%s/reply-%u.in", dir, i);
        if (remove(path))
            break;
    }
    snprintf(path, sizeof(path), "%s/reply.count", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/audio", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/text", dir);
    remove(path);
    int removed = DeleteFile((CONST_STRPTR)dir);
    printf("spoken_workspace_removed=%d\n", removed != 0);
    fflush(stdout);
    return removed && (ok || stopping());
}

/* Streaming speech (TB4). Generated text is cut into segments as tokens
 * arrive: at a sentence end followed by a space, or at a clause mark once the
 * segment is long. Each segment is phonemized, rendered with the TTS slot and
 * queued to AHI while generation continues in the library's task; the
 * chunks play back to back. The envelope runs over the whole timeline with a
 * carry between chunks, so the display stays in step. */
/* Playback starts once generation has ended or a lead of audio is queued,
 * so each later segment is ready before the earlier ones end: with 6-7
 * tokens/s and 0.6 s to phonemize and render, starting a 12-character first
 * sentence (0.8 s of speech) at once left a 1 s gap mid-reply. */
enum { envelope_window = 22050 / 50, playback_queue = 8 };

/* Experimental parameters, not architectural limits (docs/voice-roadmap.md,
 * streaming speech policy). Each can be set from ENV: for measurement:
 * VoiceFirstSegment and VoiceClauseAfter in bytes, VoicePlaybackLead in
 * seconds of queued audio. A future adaptive policy replaces the constants
 * with values derived from the measured producer speeds and underruns. */
static double setting(const char *name, double fallback, double low, double high)
{
    const char *value = getenv(name);
    char *end;
    double number = value ? strtod(value, &end) : fallback;
    if (!value || end == value || number < low || number > high)
        return fallback;
    return number;
}

struct Speaker {
    char dir[64];
    const char *phonemizer;
    int ok, acquired, playing, trace;
    unsigned segments;
    struct VoiceSegmenter segmenter;
    double lead;                /* seconds of audio queued before playback starts */
    struct VoicePlayback playback; /* local output, without the audio process */
    int playback_open, held;
    size_t held_samples;        /* queued while held: the lead built so far */
    unsigned chunks, queued;    /* chunks started and chunks queued */
    unsigned long carry_sum;    /* envelope window straddling two chunks */
    unsigned carry_count;
    size_t samples;
    double started;
    /* Where each spoken segment sits in the reply and how much audio it
       made, to estimate the text heard when playback is interrupted. */
    const char *base;
    size_t offsets[64], lengths[64], audio[64];
    size_t played_bytes;
};

static void chunk_started(void *context, int restart, const unsigned char *envelope, size_t windows)
{
    struct Speaker *speaker = context;
    ++speaker->chunks;
    emit_bytes(restart ? VOICE_ENVELOPE : VOICE_ENVELOPE_MORE, (LONG)windows, 1000 / 50,
               (const char *)envelope, windows);
    if (restart) {
        mark_once("audio_submitted");
        if (!speaker->playing)
            speaker->started = wall_seconds();
        speaker->playing = 1;
        enter(VOICE_PLAYING);
        printf("audio_timeline=%s\n", speaker->chunks > 1 ? "restart" : "start");
        fflush(stdout);
    }
}

/* ---- Audio output and capture through the persistent audio process
 * (voice-audio). Without it, playback falls back to a local queue; this
 * fallback is transitional, for guests that do not stage C:voice-audio. */

static struct VoiceAudioClient audio;
static int audio_tried;

/* The reply being played by the audio process. The queue may drain and
 * start again within one reply (an underrun): played bytes accumulate over
 * every DRAINED, and a new chunk clears drained. */
static struct {
    struct Speaker *speaker;
    int drained;
    size_t played_bytes;
    unsigned restarts;
} remote;

static struct {
    int done, onset, armed, barged;
    ULONG type;
    LONG status;
    double speech_end;
    size_t barge_played;
} capture;

/* Full duplex (VoiceDuplex=full; half by default): a listen runs through
 * each reply so the person can interrupt it. Independent of the wake model. */
static int full_duplex;
static int handsfree;

static int interrupted(void)
{
    /* Speech in the listen armed through the reply: a barge-in during
       playback, or the person speaking again before any audio. */
    return capture.armed && capture.onset;
}

static struct {
    struct VoiceWake *detector;
    int active, detected, replay_ended;
} wake;

static LONG audio_send(ULONG type, LONG value);

static int audio_ready(void)
{
    if (!audio_tried) {
        audio_tried = 1;
        BPTR lock = Lock((CONST_STRPTR)"C:voice-audio", ACCESS_READ);
        if (lock) {
            UnLock(lock);
            voice_audio_start(&audio, "C:voice-audio");
        }
        printf("voice_audio=%s\n", audio.running ? "process" : "local");
        const char *duplex = getenv("VoiceDuplex");
        if (audio.running && duplex && !strcmp(duplex, "full")) {
            full_duplex = audio_send(VOICE_AUDIO_MODE, VOICE_AUDIO_FULL) != 0;
            if (!full_duplex)
                audio_send(VOICE_AUDIO_MODE, VOICE_AUDIO_HALF);
        }
        printf("voice_duplex=%s\n", full_duplex ? "full" : "half");
        fflush(stdout);
    }
    return audio.running;
}

static void audio_event(struct VoiceAudioEvent *event)
{
    switch (event->type) {
    case VOICE_AUDIO_CHUNK:
        remote.drained = 0;
        remote.restarts += event->status != 0;
        if (remote.speaker)
            chunk_started(remote.speaker, event->status, event->envelope, event->windows);
        break;
    case VOICE_AUDIO_DRAINED:
        remote.drained = 1;
        remote.played_bytes += event->played_bytes;
        break;
    case VOICE_AUDIO_ONSET:
        capture.onset = 1;
        break;
    case VOICE_AUDIO_BARGE_IN:
        capture.barged = 1;
        capture.barge_played = event->played_bytes;
        break;
    case VOICE_AUDIO_UTTERANCE:
    case VOICE_AUDIO_SILENCE:
    case VOICE_AUDIO_FAILED:
        capture.done = 1;
        capture.type = event->type;
        capture.status = event->status;
        capture.speech_end = event->speech_end;
        break;
    case VOICE_AUDIO_BLOCK:
        if (wake.active && wake.detector && !wake.detected &&
            voice_wake_feed(wake.detector, event->block, VOICE_AUDIO_FRAME, event->first_sample) > 0)
            wake.detected = 1;
        break;
    case VOICE_AUDIO_REPLAY_END:
        wake.replay_ended = 1;
        break;
    }
}

/* Serve every pending audio event. */
static void audio_pump(void)
{
    struct VoiceAudioEvent *event;
    while ((event = voice_audio_next(&audio))) {
        audio_event(event);
        voice_audio_done(&audio, event);
    }
}

static LONG audio_send(ULONG type, LONG value)
{
    struct VoiceAudioCommand command = {.type = type, .value = value};
    return voice_audio_command(&audio, &command);
}

static int out_open(struct Speaker *speaker)
{
    if (audio_ready()) {
        memset(&remote, 0, sizeof(remote));
        remote.speaker = speaker;
        speaker->playback_open = 1;
        audio_send(VOICE_AUDIO_HOLD, 1);
    } else {
        speaker->playback_open = voice_playback_open(&speaker->playback, VOICE_TTS_RATE,
                                                     playback_queue, chunk_started, speaker);
        if (speaker->playback_open)
            voice_playback_hold(&speaker->playback, 1);
    }
    speaker->held = speaker->playback_open;
    return speaker->playback_open;
}

static void out_hold(struct Speaker *speaker, int held)
{
    if (!speaker->playback_open || speaker->held == held)
        return;
    speaker->held = held;
    if (audio.running)
        audio_send(VOICE_AUDIO_HOLD, held);
    else
        voice_playback_hold(&speaker->playback, held);
}

/* 1 queued, 0 full (wait and retry), -1 failed. */
static int out_queue(struct Speaker *speaker, const int16_t *pcm, size_t samples,
                     const unsigned char *levels, size_t windows)
{
    if (audio.running) {
        struct VoiceAudioCommand command = {
            .type = VOICE_AUDIO_QUEUE, .pcm = pcm, .samples = samples,
            .playback_rate = VOICE_TTS_RATE, .envelope = levels, .windows = windows};
        if (!voice_audio_command(&audio, &command))
            return 0;
        ++speaker->queued;
        return 1;
    }
    if (voice_playback_queue(&speaker->playback, pcm, samples, levels, windows)) {
        ++speaker->queued;
        return 1;
    }
    return speaker->playback.failed ? -1 : 0;
}

static ULONG out_signal(const struct Speaker *speaker)
{
    if (audio.running)
        return voice_audio_signal(&audio);
    return speaker && speaker->playback_open ? voice_playback_signal(&speaker->playback) : 0;
}

/* Serve completions; returns 1 while audio is playing or queued. */
static int out_poll(struct Speaker *speaker)
{
    if (audio.running) {
        audio_pump();
        /* Playing until every queued chunk has started and the queue drained. */
        return speaker && speaker->playback_open && speaker->queued &&
               (speaker->chunks < speaker->queued || !remote.drained);
    }
    return speaker && speaker->playback_open && voice_playback_poll(&speaker->playback);
}

static void out_abort(struct Speaker *speaker)
{
    if (audio.running) {
        remote.drained = 0;
        audio_send(VOICE_AUDIO_ABORT, 0);
        /* ABORT answers with DRAINED once anything was queued. */
        while (speaker->queued && !remote.drained) {
            Wait(voice_audio_signal(&audio));
            audio_pump();
        }
        audio_send(VOICE_AUDIO_HOLD, 0);
    } else {
        voice_playback_abort(&speaker->playback);
    }
}

static void out_close(struct Speaker *speaker, size_t *played, unsigned *underruns, int *failed)
{
    if (audio.running) {
        *played = remote.played_bytes;
        *underruns = remote.restarts > 1 ? remote.restarts - 1 : 0;
        *failed = 0;
        memset(&remote, 0, sizeof(remote));
        audio_send(VOICE_AUDIO_HOLD, 0);
    } else {
        *played = speaker->playback.played_bytes;
        *underruns = speaker->playback.underruns;
        *failed = speaker->playback.failed;
        voice_playback_close(&speaker->playback);
    }
    speaker->playback_open = 0;
}

static const char *phonemizer_path(void)
{
    const char *phonemizer = getenv("VOICE_PHONEMIZER");
    if (!phonemizer)
        phonemizer = "C:piper-phonemize";
    if (!*phonemizer || strlen(phonemizer) > 100 ||
        phonemizer[strspn(phonemizer,
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.:/")])
        return NULL;
    return phonemizer;
}

static int speaker_begin(struct Speaker *speaker, int trace)
{
    memset(speaker, 0, sizeof(*speaker));
    speaker->trace = trace;
    speaker->phonemizer = phonemizer_path();
    size_t first_min = (size_t)setting("VoiceFirstSegment", 40, 0, 400);
    size_t clause_after = (size_t)setting("VoiceClauseAfter", 80, 1, 400);
    speaker->lead = setting("VoicePlaybackLead", 1.5, 0, 30);
    voice_segmenter_init(&speaker->segmenter, first_min, clause_after);
    printf("stream_policy first_segment=%lu clause_after=%lu lead=%.2f\n",
           (unsigned long)first_min, (unsigned long)clause_after, speaker->lead);
    snprintf(speaker->dir, sizeof(speaker->dir), "RAM:voice-%p", (void *)FindTask(NULL));
    BPTR lock = speaker->phonemizer ? CreateDir((CONST_STRPTR)speaker->dir) : 0;
    if (!lock)
        return 0;
    UnLock(lock);
    speaker->ok = 1;
    return 1;
}

/* Envelope windows for samples, continuing the window left open by the
 * previous chunk; the last chunk closes its partial window. */
static size_t envelope(struct Speaker *speaker, const int16_t *pcm, size_t samples, int last,
                       unsigned char *levels, size_t capacity)
{
    size_t windows = 0;
    for (size_t i = 0; i < samples; ++i) {
        speaker->carry_sum += (unsigned long)(pcm[i] < 0 ? -(long)pcm[i] : pcm[i]);
        if (++speaker->carry_count == envelope_window) {
            if (windows < capacity)
                levels[windows++] = (unsigned char)(speaker->carry_sum / envelope_window * 255 / 32768);
            speaker->carry_sum = 0;
            speaker->carry_count = 0;
        }
    }
    if (last && speaker->carry_count && windows < capacity) {
        levels[windows++] = (unsigned char)(speaker->carry_sum / speaker->carry_count * 255 / 32768);
        speaker->carry_sum = 0;
        speaker->carry_count = 0;
    }
    return windows;
}

/* Phonemize, render and queue one segment. */
static void speak_segment(struct Speaker *speaker, const char *text, size_t length, int last)
{
    char path[160], stem[96], arguments[384];
    if (!speaker->ok || stopping() || interrupted())
        return;
    while (length && (*text == ' ' || *text == '\t'))
        ++text, --length;
    if (!length)
        return;
    unsigned index = ++speaker->segments;
    if (index <= 64) {
        speaker->offsets[index - 1] = (size_t)(text - speaker->base);
        speaker->lengths[index - 1] = length;
    }
    snprintf(path, sizeof(path), "%s/text-%u", speaker->dir, index);
    snprintf(stem, sizeof(stem), "%s/s%u", speaker->dir, index);
    FILE *file = fopen(path, "wb");
    int ok = file && fwrite(text, 1, length, file) == length;
    if (file)
        ok = fclose(file) == 0 && ok;
    mark_once("phonemize_start");
    if (ok && !speaker->playing)
        enter(VOICE_PHONEMIZING);
    if (ok) {
        snprintf(arguments, sizeof(arguments), "SYS:Voice SYS:Voice/faber.map %s %s", path, stem);
        ok = run_helper(speaker->phonemizer, arguments, BNULL) == 0;
    }
    remove(path);
    unsigned long pieces = 0;
    snprintf(path, sizeof(path), "%s.count", stem);
    file = ok ? fopen(path, "r") : NULL;
    ok = file && fscanf(file, "%lu", &pieces) == 1 && pieces && pieces <= 64;
    if (file)
        fclose(file);
    remove(path);
    mark_once("synthesis_start");
    if (ok && !speaker->playing)
        enter(VOICE_SYNTHESIZING);
    if (ok && !speaker->acquired) {
        ok = use_slot(&tts) == INF_OK;
        speaker->acquired = ok;
    }
    static int16_t pcm[22050 * 20];
    size_t samples = 0;
    for (unsigned long i = 1; i <= pieces; ++i) {
        snprintf(path, sizeof(path), "%s-%lu.in", stem, i);
        if (ok && !stopping()) {
            size_t added = voice_tts_render(&tts, path, pcm + samples,
                                            sizeof(pcm) / sizeof(*pcm) - samples);
            ok = added != 0;
            samples += added;
        }
        remove(path);
    }
    mark_once("synthesis_done");
    if (ok && !stopping() && !speaker->playback_open)
        ok = out_open(speaker);
    if (ok && !stopping()) {
        static unsigned char levels[VOICE_TEXT];
        size_t windows = envelope(speaker, pcm, samples, last, levels, sizeof(levels));
        int queued;
        while ((queued = out_queue(speaker, pcm, samples, levels, windows)) == 0) {
            if (stopping())
                break;
            /* A full queue is lead enough; held, it would never drain. */
            out_hold(speaker, 0);
            Wait(out_signal(speaker) | SIGBREAKF_CTRL_C);
            out_poll(speaker);
        }
        ok = queued > 0;
        speaker->samples += samples;
        if (ok && index <= 64)
            speaker->audio[index - 1] = samples;
        if (speaker->held)
            speaker->held_samples += samples;
        if (last || (double)speaker->held_samples / VOICE_TTS_RATE >= speaker->lead)
            out_hold(speaker, 0);
    }
    if (speaker->trace)
        printf("segment=%u bytes=%lu samples=%lu ok=%d\n", index, (unsigned long)length,
               (unsigned long)samples, ok);
    speaker->ok = ok;
}

/* Called with the reply generated so far: speak every segment that closed. */
static void speaker_text(struct Speaker *speaker, const char *reply, size_t length, int final)
{
    const char *segment;
    size_t size;
    int last;
    speaker->base = reply;
    while (speaker->ok &&
           voice_segmenter_next(&speaker->segmenter, reply, length, final, &segment, &size, &last))
        speak_segment(speaker, segment, size, last);
    /* Generation has ended: whatever is queued plays now. */
    if (final && speaker->playback_open)
        out_hold(speaker, 0);
    /* The three ends are distinct: text (llm_done), synthesis (here, the last
       segment queued) and playback (playback_done). */
    if (final && speaker->segments)
        mark("synthesis_end");
}

static ULONG speaker_signal(const struct Speaker *speaker)
{
    return speaker ? out_signal(speaker) : 0;
}

static void speaker_poll(struct Speaker *speaker)
{
    if (speaker)
        out_poll(speaker);
}

/* Wait for the queued audio, or abort it on stop or failure; release
 * everything. Returns 1 when the reply was spoken (or stopped) cleanly. */
static int speaker_finish(struct Speaker *speaker, int abandon)
{
    int ok = speaker->ok && !abandon;
    if (speaker->playback_open) {
        out_hold(speaker, 0);
        while (ok && !interrupted() && out_poll(speaker)) {
            if ((Wait(out_signal(speaker) | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) || stopping()) {
                stop_requested = 1;
                break;
            }
        }
        if (stopping() || !ok || interrupted())
            out_abort(speaker);
        size_t played;
        unsigned underruns;
        int failed;
        out_close(speaker, &played, &underruns, &failed);
        speaker->played_bytes = played;
        ok = ok && !failed;
        mark("playback_done");
        double seconds = played / 2.0 / VOICE_TTS_RATE;
        double wall = speaker->playing ? wall_seconds() - speaker->started : 0;
        printf("ahi_playback=%d bytes=%lu chunks=%u underruns=%u audio_seconds=%.3f "
               "playback_wall=%.3f gap_seconds=%.3f\n",
               stopping() ? 7 : interrupted() ? 8 : ok ? 0 : 1, (unsigned long)played, speaker->chunks, underruns,
               seconds, wall, wall > seconds ? wall - seconds : 0);
        if (speaker->trace)
            printf("playback_seconds=%.6f\n", wall_seconds() - speaker->started);
        puts("ahi_closed=pass");
        fflush(stdout);
    }
    if (speaker->acquired)
        voice_slot_done(&tts);
    int removed = speaker->dir[0] && DeleteFile((CONST_STRPTR)speaker->dir);
    printf("spoken_workspace_removed=%d\n", removed != 0);
    fflush(stdout);
    return removed && (ok || stopping());
}

/* The text the person heard of an interrupted reply: the segments played
 * in full and, of the segment that was playing, the share of its text
 * proportional to the share of its audio played, cut back to a word and
 * marked with an ellipsis. An approximation (see the full-duplex design);
 * empty when nothing was heard. */
static void heard_text(const struct Speaker *speaker, const char *reply, char *out, size_t size)
{
    size_t played = speaker->played_bytes / sizeof(int16_t), end = 0;
    int partial = 0;
    unsigned segments = speaker->segments < 64 ? speaker->segments : 64;
    for (unsigned i = 0; i < segments && played; ++i) {
        if (!speaker->audio[i])
            break;
        if (played >= speaker->audio[i]) {
            played -= speaker->audio[i];
            end = speaker->offsets[i] + speaker->lengths[i];
            continue;
        }
        size_t cut = speaker->lengths[i] * played / speaker->audio[i];
        while (cut && reply[speaker->offsets[i] + cut] != ' ' && reply[speaker->offsets[i] + cut - 1] != ' ')
            --cut;
        while (cut && reply[speaker->offsets[i] + cut - 1] == ' ')
            --cut;
        if (cut) {
            end = speaker->offsets[i] + cut;
            partial = 1;
        }
        break;
    }
    while (end && (reply[end - 1] == ' ' || reply[end - 1] == ','))
        --end;
    snprintf(out, size, "%.*s%s", (int)end, reply, end && partial ? "…" : "");
}

/* ---- Listening through a reply (full duplex). */

static void listen_dir(char *dir, size_t size)
{
    snprintf(dir, size, "RAM:listen-%p", (void *)FindTask(NULL));
}

/* Seconds a listen waits for speech to start: a follow-up turn in the
 * hands-free conversation waits less than an explicit listen. */
static unsigned listen_wait = 12;

/* Arm a listen that runs through the reply about to be spoken. */
static void arm_listen(void)
{
    if (capture.armed || !audio_ready() || !full_duplex)
        return;
    char dir[64];
    listen_dir(dir, sizeof(dir));
    BPTR lock = CreateDir((CONST_STRPTR)dir);
    if (!lock)
        return;
    UnLock(lock);
    memset(&capture, 0, sizeof(capture));
    struct VoiceAudioCommand command = {.type = VOICE_AUDIO_LISTEN, .value = (LONG)listen_wait,
                                        .flags = VOICE_AUDIO_THROUGH};
    snprintf(command.path, sizeof(command.path), "%s/input", dir);
    capture.armed = voice_audio_command(&audio, &command) != 0;
    if (!capture.armed)
        DeleteFile((CONST_STRPTR)dir);
}

/* End an armed listen nobody needs (a turn not followed by another). */
static void disarm_listen(void)
{
    if (!capture.armed)
        return;
    audio_send(VOICE_AUDIO_CANCEL, 0);
    while (!capture.done) {
        Wait(voice_audio_signal(&audio));
        audio_pump();
    }
    char dir[64], path[96];
    listen_dir(dir, sizeof(dir));
    const char *files[] = {"input", "input.endpoint"};
    for (unsigned i = 0; i < 2; ++i) {
        snprintf(path, sizeof(path), "%s/%s", dir, files[i]);
        remove(path);
    }
    DeleteFile((CONST_STRPTR)dir);
    capture.armed = 0;
}

/* One utterance into path through the audio process. Returns the codes of
 * dialogue-capture: 0 utterance, 5 nothing heard, 6 stopped, 20 failure. */
static LONG capture_utterance(const char *path, const char *replay)
{
    int adopted = capture.armed && !*replay;
    if (capture.armed && !adopted)
        disarm_listen();
    if (adopted) {
        /* The listen armed through the reply continues as this turn. */
        printf("listen_adopted=1 barged=%d onset=%d\n", capture.barged, capture.onset);
        capture.armed = 0;
    } else {
        memset(&capture, 0, sizeof(capture));
        /* A new listen: nothing of a reply plays or is pending, so it is not
           THROUGH one (only arm_listen's listen runs through a reply). */
        struct VoiceAudioCommand command = {.type = VOICE_AUDIO_LISTEN, .value = (LONG)listen_wait};
        snprintf(command.path, sizeof(command.path), "%s", path);
        snprintf(command.replay, sizeof(command.replay), "%s", replay);
        if (!voice_audio_command(&audio, &command))
            return 20;
    }
    /* The line the controlled harnesses wait for before speaking. */
    if (!*replay && !adopted) {
        puts("ahi_capture_rate=16000 start=0");
        fflush(stdout);
    }
    while (!capture.done) {
        ULONG got = Wait(voice_audio_signal(&audio) | SIGBREAKF_CTRL_C);
        if ((got & SIGBREAKF_CTRL_C) || stopping()) {
            stop_requested = 1;
            audio_send(VOICE_AUDIO_CANCEL, 0);
            while (!capture.done) {
                Wait(voice_audio_signal(&audio));
                audio_pump();
            }
            return 6;
        }
        audio_pump();
    }
    if (capture.type == VOICE_AUDIO_FAILED)
        return 20;
    if (capture.type == VOICE_AUDIO_UTTERANCE) {
        double endpoint = wall_seconds();
        printf("vad_endpoint=%.6f vad_hangover_seconds=%.6f\n", endpoint,
               capture.speech_end > 0 ? endpoint - capture.speech_end : 0.0);
    }
    puts("capture_closed=pass");
    fflush(stdout);
    return capture.type == VOICE_AUDIO_UTTERANCE ? 0 : 5;
}

/* Returns 1 with a transcript, 0 for no utterance or a rejected transcript,
 * 2 when stopped and -1 on failure. The capture return code distinguishes
 * silence (5) and stop (6) from failure. */
static int listen(char *line, const char *replay, const char *model)
{
    char dir[64], path[96], arguments[384];
    listen_dir(dir, sizeof(dir));
    if (!capture.armed || *replay) {
        if (capture.armed)
            disarm_listen();
        BPTR lock = CreateDir((CONST_STRPTR)dir);
        if (!lock)
            return -1;
        UnLock(lock);
    }
    int result = -1;
    printf("capture_attempt=%u guest_free=%lu\n", attempt, (unsigned long)AvailMem(MEMF_ANY));
    fflush(stdout);
    enter(VOICE_CAPTURING);
    snprintf(arguments, sizeof(arguments), "%s/input %s", dir, replay);
    snprintf(path, sizeof(path), "%s/input", dir);
    LONG capture = stopping() ? 6 : audio_ready() ? capture_utterance(path, replay)
                                                 : run_helper("C:dialogue-capture", arguments, BNULL);
    mark("capture_closed");
    snprintf(path, sizeof(path), "%s/input.endpoint", dir);
    FILE *endpoint = fopen(path, "r");
    if (endpoint) {
        if (fscanf(endpoint, "speech_end=%lf", &speech_end) != 1)
            speech_end = 0;
        fclose(endpoint);
    }
    if (capture == 6 || stopping()) {
        result = 2;
    } else if (capture == 5) {
        puts("turn=no_utterance");
        result = 0;
    } else if (!capture) {
        double start = wall_seconds();
        enter(VOICE_TRANSCRIBING);
        snprintf(arguments, sizeof(arguments), "%s/input %s/features", dir, dir);
        LONG status = run_helper("C:stt-fbank", arguments, BNULL);
        mark("features_done");
        if (!status && !stopping() && stt_slot && !strcmp(model, default_stt)) {
            snprintf(path, sizeof(path), "%s/features", dir);
            char text[VOICE_LINE];
            int recognized = -1;
            if (use_slot(&stt) == INF_OK) {
                recognized = voice_stt_run(&stt, path, text, sizeof(text));
                voice_slot_done(&stt);
            }
            mark("transcribed");
            status = recognized < 0 ? -1 : 0;
            /* Same row as the helper's, read below. */
            snprintf(path, sizeof(path), "%s/stt", dir);
            FILE *rows = fopen(path, "w");
            if (rows) {
                if (recognized > 0)
                    fprintf(rows, "native_transcript=%s\n", text);
                fclose(rows);
            }
        } else if (!status && !stopping()) {
            snprintf(path, sizeof(path), "%s/stt", dir);
            BPTR output = Open((CONST_STRPTR)path, MODE_NEWFILE);
            status = -1;
            if (output) {
                snprintf(arguments, sizeof(arguments),
                         "%s %s/features %s/scores SYS:Voice/tokens.txt --shared", model, dir, dir);
                status = run_helper("C:jvscribe-library", arguments, output);
                Close(output);
                mark("transcribed");
            }
        }
        snprintf(path, sizeof(path), "%s/stt", dir);
        FILE *log = fopen(path, "r");
        result = 0;
        if (log) {
            char row[VOICE_LINE + 64];
            while (fgets(row, sizeof(row), log)) {
                fputs(row, stdout);
                const char prefix[] = "native_transcript=";
                if (!status && !stopping() && !strncmp(row, prefix, sizeof(prefix) - 1)) {
                    const char *text = row + sizeof(prefix) - 1;
                    size_t len = strcspn(text, "\r\n");
                    if (len && len < VOICE_LINE && text[len]) {
                        memcpy(line, text, len);
                        line[len] = 0;
                        result = 1;
                    }
                }
            }
            fclose(log);
        }
        printf("stt_wall_seconds=%.6f guest_free=%lu\n", wall_seconds() - start,
               (unsigned long)AvailMem(MEMF_ANY));
        if (stopping())
            result = 2;
        else if (!result)
            puts("turn=stt_rejected");
    }
    if (result == 1)
        emit(VOICE_HEARD, 0, 0, line);
    const char *files[] = {"input", "input.endpoint", "features", "scores", "stt"};
    for (unsigned i = 0; i < sizeof(files) / sizeof(*files); ++i) {
        snprintf(path, sizeof(path), "%s/%s", dir, files[i]);
        remove(path);
    }
    int removed = DeleteFile((CONST_STRPTR)dir) != 0;
    printf("capture_workspace_removed=%d\n", removed);
    fflush(stdout);
    return removed ? result : -1;
}

/* Text to put before the next user turn: an interruption that came before
 * any audio was heard merges the two user turns. */
static char merge_prefix[VOICE_LINE];

/* Keep one exchange, dropping the first turns that no longer fit. */
static void remember(const char *line, const char *reply, size_t first)
{
    count -= first;
    memmove(history, history + first, count * sizeof(*history));
    snprintf(history[count].user, sizeof(history[count].user), "%s", line);
    snprintf(history[count].reply, sizeof(history[count].reply), "%s", reply);
    ++count;
}

/* An interrupted reply: history keeps what was heard; if nothing was, the
 * next user turn carries this one. */
static LONG interrupted_turn(struct Speaker *speaker, const char *reply, const char *line, size_t first)
{
    char heard[VOICE_TEXT];
    heard_text(speaker, reply, heard, sizeof(heard));
    printf("turn=interrupted played_bytes=%lu reply_heard=%s\n", (unsigned long)speaker->played_bytes,
           heard);
    fflush(stdout);
    if (*heard) {
        remember(line, heard, first);
    } else {
        snprintf(merge_prefix, sizeof(merge_prefix), "%s", line);
        puts("turn=merged_with_next");
    }
    return VOICE_TURN_INTERRUPTED;
}

static LONG reply_turn(struct InfContext *context, struct InfSession *session, const char *line)
{
    if (!*line)
        return VOICE_TURN_IGNORED;
    if (chatml && strstr(line, "<|")) {
        puts("input=reserved_marker");
        return VOICE_TURN_IGNORED;
    }
    char prompt[4097], generated[VOICE_TEXT];
    size_t first = count == turn_limit ? 1 : 0;
    LONG status;
    ULONG tokens = 0;
    double start = wall_seconds();
    /* Streaming speech when the TTS slot serves this worker; the helper path
       (speak) remains for a guest without it. */
    struct Speaker speaker;
    int streaming = spoken && tts_slot && chatml && setting("VoiceStreaming", 1, 0, 1) != 0;
    if (streaming && !speaker_begin(&speaker, attempt != 0)) {
        fputs("Spoken reply failed\n", stderr);
        return VOICE_TURN_FAILED;
    }
    /* Full duplex: listen through the reply, so the person can interrupt. */
    if (streaming)
        arm_listen();
    enter(VOICE_GENERATING);
    for (;;) {
        status = INF_INVALID;
        if (make_prompt(prompt, sizeof(prompt), history + first, count - first, line, attempt != 0)) {
            if (attempt) {
                printf("submitted_context_begin\n%s\nsubmitted_context_end\n", prompt);
                printf("generation_guest_free=%lu\n", (unsigned long)AvailMem(MEMF_ANY));
                fflush(stdout);
            }
            status = generate(context, session, prompt, generated, &tokens,
                              streaming ? &speaker : NULL);
        }
        if (status != INF_INVALID || first == count)
            break;
        ++first;
        printf("history_trimmed=%lu\n", (unsigned long)first);
    }
    if (status == INF_CANCELED && interrupted() && !stopping()) {
        printf("request_status=%ld\n", (long)status);
        speaker_finish(&speaker, 1);
        return interrupted_turn(&speaker, generated, line, first);
    }
    if (status == INF_CANCELED || status == INF_INVALID) {
        printf("request_status=%ld\n", (long)status);
        if (streaming)
            speaker_finish(&speaker, 1);
        return stopping() ? VOICE_TURN_STOPPED : VOICE_TURN_IGNORED;
    }
    if (status != INF_OK) {
        fprintf(stderr, "Generation failed: %ld\n", (long)status);
        if (streaming)
            speaker_finish(&speaker, 1);
        return VOICE_TURN_FAILED;
    }
    if (streaming)
        speaker_text(&speaker, generated, strlen(generated), 1);
    char *reply = generated + strspn(generated, " \t\r\n");
    reply[strcspn(reply, "\r\n")] = 0;
    if (!*reply || (chatml && strstr(reply, "<|"))) {
        puts("reply=empty");
        if (streaming)
            speaker_finish(&speaker, 1);
        return VOICE_TURN_IGNORED;
    }
    printf("reply=%s\n", reply);
    printf("history_turns=%lu\n", (unsigned long)(count - first));
    printf("generated_tokens=%lu request_wall_seconds=%.6f\n",
           (unsigned long)tokens, wall_seconds() - start);
    emit(VOICE_REPLY, 0, 0, reply);
    if (streaming && !speaker_finish(&speaker, 0)) {
        fputs("Spoken reply failed\n", stderr);
        return VOICE_TURN_FAILED;
    }
    if (streaming && interrupted() && !stopping())
        return interrupted_turn(&speaker, reply, line, first);
    if (!streaming && spoken && !speak(reply, start, attempt != 0)) {
        fputs("Spoken reply failed\n", stderr);
        return VOICE_TURN_FAILED;
    }
    if (stopping())
        return VOICE_TURN_STOPPED;
    remember(line, reply, first);
    return VOICE_TURN_REPLIED;
}

static LONG turn(struct InfContext *context, struct InfSession *session,
                 const struct VoiceCommand *command)
{
    char line[VOICE_LINE];
    LONG result;
    int listening = command->type != VOICE_TEXT_TURN;
    if (!listening)
        snprintf(line, sizeof(line), "%s", command->text);
    /* An interrupted reply continues with what the person said over it. */
    for (int first = 1;; first = 0) {
        if (listening) {
            if (!spoken)
                return VOICE_TURN_FAILED;
            ++attempt;
            int received = listen(line, first ? command->replay : "",
                                  *command->stt_model ? command->stt_model : default_stt);
            if (received < 0)
                return VOICE_TURN_FAILED;
            if (received == 2)
                return VOICE_TURN_STOPPED;
            if (!received) {
                *merge_prefix = 0;
                return VOICE_TURN_NO_UTTERANCE;
            }
        }
        if (*merge_prefix) {
            /* Both are bounded lines; the merge keeps what fits. */
            char merged[2 * VOICE_LINE + 1];
            snprintf(merged, sizeof(merged), "%s %s", merge_prefix, line);
            merged[VOICE_LINE - 1] = 0;
            memcpy(line, merged, VOICE_LINE);
            *merge_prefix = 0;
            printf("merged_turn=%s\n", line);
        }
        result = reply_turn(context, session, line);
        /* The reply is over, even one that spoke nothing: the armed listen's
           silence wait may start. */
        if (capture.armed && result != VOICE_TURN_INTERRUPTED)
            audio_send(VOICE_AUDIO_REPLY_DONE, 0);
        if (result != VOICE_TURN_INTERRUPTED || stopping())
            break;
        listening = 1;
    }
    /* Outside the hands-free conversation nobody takes the armed listen. */
    if (!handsfree)
        disarm_listen();
    return result;
}

/* One turn with its report. */
static LONG run_turn(struct InfContext *context, struct InfSession *session,
                     const struct VoiceCommand *command, int ready)
{
    mark_count = 0;
    speech_end = 0;
    mark("command");
    LONG result = ready ? turn(context, session, command) : VOICE_TURN_FAILED;
    if (stopping())
        result = VOICE_TURN_STOPPED;
    latency_summary();
    emit(VOICE_TURN_DONE, result, 0, NULL);
    /* Idle point: one slot may become resident again. */
    if (spoken && residency && !stopping())
        voice_slots_idle(slots);
    return result;
}

/* ---- Hands-free conversation: wake word, turn, follow-up turns. ---- */

static char wake_replay[VOICE_PATH], first_replay[VOICE_PATH];

static int command_waiting(void)
{
    Forbid();
    int waiting = control->mp_MsgList.lh_Head->ln_Succ != NULL;
    Permit();
    return waiting;
}

/* Wait for the wake word. Returns 1 when heard, 0 when a command arrived, a
 * stop came or a replay ended without it, -1 when wake listening cannot run. */
static int await_wake(void)
{
    if (!audio_ready())
        return -1;
    /* Back to waiting: no listen runs through anything now. */
    disarm_listen();
    if (!wake.detector) {
        const char *model = getenv("VoiceWakeModel");
        wake.detector = voice_wake_open(InferenceBase, model && *model ? model
                                                                       : "SYS:Voice/wake.ifg");
        if (!wake.detector)
            return -1;
    }
    voice_wake_reset(wake.detector);
    wake.detected = 0;
    wake.replay_ended = 0;
    wake.active = 1;
    struct VoiceAudioCommand watch = {.type = VOICE_AUDIO_WATCH};
    snprintf(watch.replay, sizeof(watch.replay), "%s", wake_replay);
    int replaying = *wake_replay != 0;
    *wake_replay = 0;
    if (!voice_audio_command(&audio, &watch)) {
        wake.active = 0;
        return -1;
    }
    enter(VOICE_WAITING);
    /* Clients show the phrase; it comes from the model's descriptor. */
    emit(VOICE_WAKE, 2, 0, voice_wake_phrase(wake.detector));
    puts("wake_listening=1");
    fflush(stdout);
    while (!wake.detected && !(replaying && wake.replay_ended)) {
        if (command_waiting() || stopping())
            break;
        ULONG got = Wait(voice_audio_signal(&audio) | (1UL << control->mp_SigBit) |
                         SIGBREAKF_CTRL_C);
        if (got & SIGBREAKF_CTRL_C)
            stop_requested = 1;
        audio_pump();
    }
    wake.active = 0;
    audio_send(VOICE_AUDIO_CANCEL, 0);
    audio_pump();
    printf("wake_peak=%.6f detected=%d\n", (double)voice_wake_peak(wake.detector), wake.detected);
    fflush(stdout);
    if (wake.detected)
        emit(VOICE_WAKE, 1, 0, NULL);
    else if (replaying && wake.replay_ended)
        emit(VOICE_WAKE, 0, 0, NULL);
    return wake.detected;
}

/* One hands-free cycle: the wake word, then turns while each one hears
 * something. Returns when idle again or a command needs serving. */
static void handsfree_cycle(struct InfContext *context, struct InfSession *session, int ready)
{
    int woke = await_wake();
    if (woke < 0) {
        fputs("Hands-free listening is not available\n", stderr);
        handsfree = 0;
        emit(VOICE_WAKE, -1, 0, NULL);
        return;
    }
    if (!woke)
        return;
    for (int first = 1; handsfree && !command_waiting() && !stopping(); first = 0) {
        struct VoiceCommand listen_command = {.type = VOICE_LISTEN_TURN};
        if (first) {
            snprintf(listen_command.replay, sizeof(listen_command.replay), "%s", first_replay);
            *first_replay = 0;
        }
        /* After a reply, a follow-up turn needs no wake word; the audio
           process ignores the reply's tail (VoiceEchoGuard). */
        listen_wait = 8;
        LONG result = run_turn(context, session, &listen_command, ready);
        listen_wait = 12;
        if (result != VOICE_TURN_REPLIED)
            break;
    }
}

/* Serve commands until quit. A turn reports VOICE_TURN_DONE; a stop advances
 * the generation after the turn has unwound. */
static void serve(struct InfContext *context, struct InfSession *session, int ready)
{
    for (;;) {
        struct VoiceCommand *command = (struct VoiceCommand *)GetMsg(control);
        if (!command) {
            if (handsfree && ready && spoken && !stopping()) {
                handsfree_cycle(context, session, ready);
                continue;
            }
            Wait(1UL << control->mp_SigBit);
            continue;
        }
        command->result = VOICE_COMMAND_DONE;
        switch (command->type) {
        case VOICE_TEXT_TURN:
        case VOICE_LISTEN_TURN:
            if (stopping())
                command->result = VOICE_COMMAND_DROPPED;
            else
                run_turn(context, session, command, ready);
            break;
        case VOICE_HANDSFREE:
            handsfree = !strcmp(command->text, "on");
            snprintf(wake_replay, sizeof(wake_replay), "%s", command->replay);
            snprintf(first_replay, sizeof(first_replay), "%s", command->stt_model);
            printf("handsfree=%d\n", handsfree);
            fflush(stdout);
            break;
        case VOICE_RESET:
            count = 0;
            ++generation;
            puts("history=reset");
            emit(VOICE_RESET_DONE, 0, 0, NULL);
            break;
        case VOICE_STOP:
        case VOICE_QUIT:
            /* Clear the stop only when no later stop or quit is queued. */
            stop_requested = 0;
            SetSignal(0, SIGBREAKF_CTRL_C);
            ++generation;
            if (command->type == VOICE_QUIT) {
                ReplyMsg(&command->message);
                return;
            }
            stopping();
            emit(VOICE_STOPPED, 0, 0, NULL);
            break;
        default:
            command->result = VOICE_COMMAND_DROPPED;
            break;
        }
        ReplyMsg(&command->message);
    }
}

/* Prepare the speech slots and make them resident as far as the library
 * admits them. SetEnv VoiceResident 0 makes every use load and release. */
static void open_slots(void)
{
    const char *choice = getenv("VoiceResident");
    residency = !(choice && !strcmp(choice, "0"));
    stt_slot = voice_slot_init(&stt, VOICE_STT, "stt", default_stt, "SYS:Voice/tokens.txt");
    tts_slot = voice_slot_init(&tts, VOICE_TTS, "tts", "SYS:Voice/faber.ort", NULL);
    struct VoiceSlot *usable[3] = {NULL, NULL, NULL}, **next = usable;
    if (tts_slot)
        *next++ = &tts;
    if (stt_slot)
        *next++ = &stt;
    memcpy(slots, usable, sizeof(usable));
    double start = wall_seconds();
    while (residency && voice_slots_idle(slots))
        ;
    printf("voice_slots stt=%d tts=%d residency=%d seconds=%.3f guest_free=%lu\n", stt_slot,
           tts_slot, residency, wall_seconds() - start, (unsigned long)AvailMem(MEMF_ANY));
}

int main(int argc, char **argv)
{
    int text = argc == 3;
    spoken = argc == 4 && !strcmp(argv[3], "--speak");
    chatml = spoken || (argc == 4 && !strcmp(argv[3], "--chatml"));
    if (!text && !chatml)
        return 20;
    struct CommandLineInterface *cli = Cli();
    helper_stack = cli ? cli->cli_DefaultStack * CLI_DEFAULTSTACK_UNIT : 0;
    if (helper_stack < 262144)
        helper_stack = 262144;
    control = CreateMsgPort();
    returns = CreateMsgPort();
    for (unsigned i = 0; control && returns && i < event_pool; ++i) {
        pool[i] = AllocVec(sizeof(*pool[i]), MEMF_PUBLIC | MEMF_CLEAR);
        if (!pool[i])
            break;
        pool[i]->message.mn_ReplyPort = returns;
        pool[i]->message.mn_Length = sizeof(*pool[i]);
        ++free_events;
    }
    Forbid();
    events = FindPort((CONST_STRPTR)argv[1]);
    Permit();
    if (!events || free_events != event_pool) {
        for (unsigned i = 0; i < free_events; ++i)
            FreeVec(pool[i]);
        DeleteMsgPort(returns);
        DeleteMsgPort(control);
        return 20;
    }

    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library",
                                chatml ? INF_GENERATION_OPTIONS_VERSION : INF_E4_VERSION);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    LONG status = INF_UNSUPPORTED;
    ULONG before = AvailMem(MEMF_ANY);
    double start = wall_seconds();
    if (InferenceBase) {
        printf("guest_free_before_load=%lu largest=%lu\n", (unsigned long)before,
               (unsigned long)AvailMem(MEMF_LARGEST));
        fflush(stdout);
        status = InfLoadModelFile(INF_BACKEND_LLAMA_CPU, INF_FORMAT_GGUF_V3,
                                  (CONST_STRPTR)argv[2], &model);
        printf("model_load_status=%ld\n", (long)status);
        fflush(stdout);
        if (status == INF_OK)
            status = InfCreateSession(model, &session, NULL);
        printf("session_open_status=%ld\n", (long)status);
        fflush(stdout);
        if (status == INF_OK)
            status = InfCreateContext(&context);
        if (status == INF_OK && spoken)
            open_slots();
        if (status == INF_OK)
            printf("guest_free_before=%lu guest_free_loaded=%lu startup_wall_seconds=%.6f\n",
                   (unsigned long)before, (unsigned long)AvailMem(MEMF_ANY),
                   wall_seconds() - start);
        else
            fprintf(stderr, "Dialogue startup failed: %ld\n", (long)status);
    }
    emit(VOICE_READY, status, 0, NULL);
    serve(context, session, status == INF_OK);

    int released = 1;
    /* The audio process first: it may still deliver events to this worker. */
    if (audio.running)
        voice_audio_stop(&audio, audio_event);
    if (wake.detector) {
        voice_wake_close(wake.detector);
        wake.detector = NULL;
    }
    if (voice_slot_close(&stt) != INF_OK || voice_slot_close(&tts) != INF_OK)
        released = 0;
    if (context && InfCloseContext(context) != INF_OK)
        released = 0;
    if (session && InfReleaseSession(session) != INF_OK)
        released = 0;
    if (model && InfReleaseModel(model) != INF_OK)
        released = 0;
    if (spoken)
        puts("dialogue_handles_released");
    int expunged = 0;
    if (InferenceBase) {
        RemLibrary(InferenceBase);
        CloseLibrary(InferenceBase);
        Forbid();
        expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
        Permit();
    }
    emit(VOICE_EXIT, released ? 0 : 20, expunged, NULL);
    while (collect_events(), free_events < event_pool)
        WaitPort(returns);
    /* The client sends nothing after quit; return anything that raced it. */
    struct Message *message;
    while ((message = GetMsg(control))) {
        ((struct VoiceCommand *)message)->result = VOICE_COMMAND_DROPPED;
        ReplyMsg(message);
    }
    for (unsigned i = 0; i < event_pool; ++i)
        FreeVec(pool[i]);
    DeleteMsgPort(returns);
    DeleteMsgPort(control);
    return 0;
}
