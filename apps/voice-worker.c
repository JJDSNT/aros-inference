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
        if (!canceled && stopping()) {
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
    return stopping() ? INF_CANCELED : valid ? completion.status : INF_EXECUTION_FAILED;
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
    struct VoicePlayback playback;
    int playback_open;
    unsigned long carry_sum;    /* envelope window straddling two chunks */
    unsigned carry_count;
    size_t samples;
    double started;
};

static void chunk_started(void *context, int restart, const unsigned char *envelope, size_t windows)
{
    struct Speaker *speaker = context;
    emit_bytes(restart ? VOICE_ENVELOPE : VOICE_ENVELOPE_MORE, (LONG)windows, 1000 / 50,
               (const char *)envelope, windows);
    if (restart) {
        mark_once("audio_submitted");
        if (!speaker->playing)
            speaker->started = wall_seconds();
        speaker->playing = 1;
        enter(VOICE_PLAYING);
        printf("audio_timeline=%s\n", speaker->playback.chunks > 1 ? "restart" : "start");
        fflush(stdout);
    }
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
    if (!speaker->ok || stopping())
        return;
    while (length && (*text == ' ' || *text == '\t'))
        ++text, --length;
    if (!length)
        return;
    unsigned index = ++speaker->segments;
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
    if (ok && !stopping() && !speaker->playback_open) {
        speaker->playback_open = voice_playback_open(&speaker->playback, VOICE_TTS_RATE,
                                                     playback_queue, chunk_started, speaker);
        ok = speaker->playback_open;
        if (ok)
            voice_playback_hold(&speaker->playback, 1);
    }
    if (ok && !stopping()) {
        static unsigned char levels[VOICE_TEXT];
        size_t windows = envelope(speaker, pcm, samples, last, levels, sizeof(levels));
        while (!voice_playback_queue(&speaker->playback, pcm, samples, levels, windows)) {
            if (speaker->playback.failed || stopping()) {
                ok = 0;
                break;
            }
            /* A full queue is lead enough; held, it would never drain. */
            voice_playback_hold(&speaker->playback, 0);
            Wait(voice_playback_signal(&speaker->playback) | SIGBREAKF_CTRL_C);
        }
        speaker->samples += samples;
        if (last || voice_playback_waiting(&speaker->playback) >= speaker->lead)
            voice_playback_hold(&speaker->playback, 0);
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
    while (speaker->ok &&
           voice_segmenter_next(&speaker->segmenter, reply, length, final, &segment, &size, &last))
        speak_segment(speaker, segment, size, last);
    /* Generation has ended: whatever is queued plays now. */
    if (final && speaker->playback_open)
        voice_playback_hold(&speaker->playback, 0);
    /* The three ends are distinct: text (llm_done), synthesis (here, the last
       segment queued) and playback (playback_done). */
    if (final && speaker->segments)
        mark("synthesis_end");
}

static ULONG speaker_signal(const struct Speaker *speaker)
{
    return speaker && speaker->playback_open ? voice_playback_signal(&speaker->playback) : 0;
}

static void speaker_poll(struct Speaker *speaker)
{
    if (speaker && speaker->playback_open)
        voice_playback_poll(&speaker->playback);
}

/* Wait for the queued audio, or abort it on stop or failure; release
 * everything. Returns 1 when the reply was spoken (or stopped) cleanly. */
static int speaker_finish(struct Speaker *speaker, int abandon)
{
    int ok = speaker->ok && !abandon;
    if (speaker->playback_open) {
        while (ok && voice_playback_poll(&speaker->playback)) {
            if ((Wait(voice_playback_signal(&speaker->playback) | SIGBREAKF_CTRL_C) &
                 SIGBREAKF_CTRL_C) || stopping()) {
                stop_requested = 1;
                break;
            }
        }
        if (stopping() || !ok)
            voice_playback_abort(&speaker->playback);
        ok = ok && !speaker->playback.failed;
        mark("playback_done");
        double audio = speaker->playback.played_bytes / 2.0 / VOICE_TTS_RATE;
        double wall = speaker->playing ? wall_seconds() - speaker->started : 0;
        printf("ahi_playback=%d bytes=%lu chunks=%u underruns=%u audio_seconds=%.3f "
               "playback_wall=%.3f gap_seconds=%.3f\n",
               stopping() ? 7 : ok ? 0 : 1, (unsigned long)speaker->playback.played_bytes,
               speaker->playback.chunks, speaker->playback.underruns, audio, wall,
               wall > audio ? wall - audio : 0);
        if (speaker->trace)
            printf("playback_seconds=%.6f\n", wall_seconds() - speaker->started);
        voice_playback_close(&speaker->playback);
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

/* Returns 1 with a transcript, 0 for no utterance or a rejected transcript,
 * 2 when stopped and -1 on failure. The capture return code distinguishes
 * silence (5) and stop (6) from failure. */
static int listen(char *line, const char *replay, const char *model)
{
    char dir[64], path[96], arguments[384];
    snprintf(dir, sizeof(dir), "RAM:listen-%p", (void *)FindTask(NULL));
    BPTR lock = CreateDir((CONST_STRPTR)dir);
    if (!lock)
        return -1;
    UnLock(lock);
    int result = -1;
    printf("capture_attempt=%u guest_free=%lu\n", attempt, (unsigned long)AvailMem(MEMF_ANY));
    fflush(stdout);
    enter(VOICE_CAPTURING);
    snprintf(arguments, sizeof(arguments), "%s/input %s", dir, replay);
    LONG capture = stopping() ? 6 : run_helper("C:dialogue-capture", arguments, BNULL);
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
    if (!streaming && spoken && !speak(reply, start, attempt != 0)) {
        fputs("Spoken reply failed\n", stderr);
        return VOICE_TURN_FAILED;
    }
    if (stopping())
        return VOICE_TURN_STOPPED;
    count -= first;
    memmove(history, history + first, count * sizeof(*history));
    strcpy(history[count].user, line);
    strcpy(history[count].reply, reply);
    ++count;
    return VOICE_TURN_REPLIED;
}

static LONG turn(struct InfContext *context, struct InfSession *session,
                 const struct VoiceCommand *command)
{
    char line[VOICE_LINE];
    if (command->type == VOICE_TEXT_TURN) {
        snprintf(line, sizeof(line), "%s", command->text);
    } else {
        if (!spoken)
            return VOICE_TURN_FAILED;
        ++attempt;
        int received = listen(line, command->replay,
                              *command->stt_model ? command->stt_model : default_stt);
        if (received < 0)
            return VOICE_TURN_FAILED;
        if (received == 2)
            return VOICE_TURN_STOPPED;
        if (!received)
            return VOICE_TURN_NO_UTTERANCE;
    }
    return reply_turn(context, session, line);
}

/* Serve commands until quit. A turn reports VOICE_TURN_DONE; a stop advances
 * the generation after the turn has unwound. */
static void serve(struct InfContext *context, struct InfSession *session, int ready)
{
    for (;;) {
        struct VoiceCommand *command;
        while (!(command = (struct VoiceCommand *)GetMsg(control)))
            Wait(1UL << control->mp_SigBit);
        command->result = VOICE_COMMAND_DONE;
        switch (command->type) {
        case VOICE_TEXT_TURN:
        case VOICE_LISTEN_TURN:
            if (stopping()) {
                command->result = VOICE_COMMAND_DROPPED;
            } else {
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
            }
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
