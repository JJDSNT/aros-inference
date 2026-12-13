#define _POSIX_C_SOURCE 200112L
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/inference.h>

#include "voice-sessions.h"

/* Same limits as the jvscribe-library and piper-pcm helpers. */
enum { STT_FRAMES = 2000, STT_BINS = 80, STT_TOKENS = 500,
       TTS_SAMPLES = VOICE_TTS_RATE * 20, TTS_IDS = 256 };
static float features[STT_FRAMES][STT_BINS], scores[STT_FRAMES][STT_TOKENS];
static float waveform[TTS_SAMPLES];

static double now_seconds(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC, &now) ? 0 : now.tv_sec + now.tv_nsec * 1e-9;
}

/* Backoff after a refusal or an eviction: 30 s, doubling, at most 16 min. */
static double backoff(unsigned refusals)
{
    double seconds = 30;
    for (unsigned i = 1; i < refusals && seconds < 960; ++i)
        seconds *= 2;
    return seconds;
}

static void refused(struct VoiceSlot *slot, const char *why)
{
    ++slot->refusals;
    slot->retry_after = now_seconds() + backoff(slot->refusals);
    printf("voice_slot=%s %s refusals=%u retry_in=%.0f\n", slot->name, why, slot->refusals,
           backoff(slot->refusals));
}

static LONG load(struct VoiceSlot *slot)
{
    struct InfModel *model = NULL;
    ULONG format = 0, before = AvailMem(MEMF_ANY);
    double start = now_seconds();
    LONG status = InfQueryBackend(INF_BACKEND_ORT_CPU, &format);
    if (status == INF_OK && format != INF_FORMAT_ORT)
        status = INF_UNSUPPORTED;
    if (status == INF_OK)
        status = InfLoadModelFile(INF_BACKEND_ORT_CPU, format, (CONST_STRPTR)slot->model, &model);
    if (status == INF_OK)
        status = InfCreateSession(model, &slot->session, NULL);
    /* The session keeps what it needs; the model handle can go. */
    if (model && InfReleaseModel(model) != INF_OK && status == INF_OK) {
        InfReleaseSession(slot->session);
        slot->session = NULL;
        status = INF_EXECUTION_FAILED;
    }
    if (status == INF_OK) {
        ULONG after = AvailMem(MEMF_ANY);
        slot->load_seconds = now_seconds() - start;
        slot->load_bytes = before > after ? before - after : 0;
    }
    printf("voice_slot=%s load_status=%ld seconds=%.3f bytes=%lu guest_free=%lu\n", slot->name,
           (long)status, status == INF_OK ? slot->load_seconds : 0,
           status == INF_OK ? (unsigned long)slot->load_bytes : 0UL,
           (unsigned long)AvailMem(MEMF_ANY));
    return status;
}

static LONG unload(struct VoiceSlot *slot)
{
    LONG status = slot->session ? InfReleaseSession(slot->session) : INF_OK;
    slot->session = NULL;
    slot->resident = 0;
    return status;
}

/* Seconds saved per byte kept; unknown costs count as high benefit so a
 * slot is measured before it is judged. */
static double benefit(const struct VoiceSlot *slot)
{
    return slot->load_bytes ? slot->load_seconds / slot->load_bytes : 1;
}

int voice_slot_init(struct VoiceSlot *slot, enum VoiceKind kind, const char *name,
                    const char *model, const char *tokens)
{
    memset(slot, 0, sizeof(*slot));
    slot->kind = kind;
    slot->name = name;
    if (strlen(model) >= sizeof(slot->model))
        return 0;
    strcpy(slot->model, model);
    if (kind != VOICE_STT)
        return 1;
    FILE *input = tokens ? fopen(tokens, "r") : NULL;
    if (!input)
        return 0;
    char line[128];
    int valid = 1;
    for (unsigned i = 0; valid && i < STT_TOKENS; ++i) {
        char *separator = NULL, *end;
        valid = fgets(line, sizeof(line), input) && (separator = strrchr(line, ' ')) &&
                separator != line && (size_t)(separator - line) < sizeof(slot->vocabulary[0]) &&
                strtoul(separator + 1, &end, 10) == i && *end == '\n';
        if (valid) {
            *separator = 0;
            strcpy(slot->vocabulary[i], line);
        }
    }
    fclose(input);
    return valid;
}

LONG voice_slot_acquire(struct VoiceSlot *slot, struct VoiceSlot **others)
{
    if (slot->session) {
        slot->in_use = 1;
        return INF_OK;
    }
    LONG status = load(slot);
    /* Refused: release idle resident slots, least benefit per byte first. */
    while (status == INF_NO_MEMORY && others) {
        struct VoiceSlot *victim = NULL;
        for (struct VoiceSlot **other = others; *other; ++other)
            if (*other != slot && (*other)->session && !(*other)->in_use &&
                (!victim || benefit(*other) < benefit(victim)))
                victim = *other;
        if (!victim)
            break;
        unload(victim);
        refused(victim, "evicted");
        status = load(slot);
    }
    if (status != INF_OK) {
        if (status == INF_NO_MEMORY)
            refused(slot, "refused");
        return status;
    }
    slot->in_use = 1;
    /* Loaded while backing off: serve this turn and release it after. */
    slot->resident = !slot->retry_after || now_seconds() >= slot->retry_after;
    if (slot->resident) {
        slot->refusals = 0;
        slot->retry_after = 0;
    }
    printf("voice_slot=%s %s\n", slot->name, slot->resident ? "resident" : "transient");
    return INF_OK;
}

void voice_slot_done(struct VoiceSlot *slot)
{
    slot->in_use = 0;
    if (!slot->resident && slot->session) {
        unload(slot);
        printf("voice_slot=%s released guest_free=%lu\n", slot->name,
               (unsigned long)AvailMem(MEMF_ANY));
    }
}

int voice_slots_idle(struct VoiceSlot **slots)
{
    struct VoiceSlot *best = NULL;
    double now = now_seconds();
    for (struct VoiceSlot **slot = slots; *slot; ++slot)
        if (!(*slot)->session && (!(*slot)->retry_after || now >= (*slot)->retry_after) &&
            (!best || benefit(*slot) > benefit(best)))
            best = *slot;
    if (!best)
        return 0;
    LONG status = load(best);
    if (status != INF_OK) {
        if (status == INF_NO_MEMORY)
            refused(best, "refused");
        else
            best->retry_after = now + backoff(++best->refusals);
        return 0;
    }
    best->resident = 1;
    best->refusals = 0;
    best->retry_after = 0;
    printf("voice_slot=%s resident\n", best->name);
    return 1;
}

LONG voice_slot_close(struct VoiceSlot *slot)
{
    slot->in_use = 0;
    return unload(slot);
}

int voice_stt_run(struct VoiceSlot *stt, const char *path, char *text, size_t capacity)
{
    FILE *input = fopen(path, "rb");
    if (!input || !capacity)
        return input ? fclose(input), -1 : -1;
    size_t bytes = fread(features, 1, sizeof(features), input);
    int valid = bytes && bytes % sizeof(features[0]) == 0 && fgetc(input) == EOF && !ferror(input);
    fclose(input);
    if (!valid)
        return -1;
    ULONG frames = bytes / sizeof(features[0]);
    int64_t length = -1, input_length = frames;
    struct InfNamedTensor in[] = {
        {(CONST_STRPTR)"x", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 3, {1, frames, STT_BINS},
                              bytes, 4}, features, bytes}},
        {(CONST_STRPTR)"x_lens", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 1, {1}, 8, 8},
                                   &input_length, 8}},
    };
    struct InfNamedTensor out[] = {
        {(CONST_STRPTR)"log_probs", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 0, {0}, 0, 0},
                                      scores, sizeof(scores)}},
        {(CONST_STRPTR)"log_probs_len", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 0, {0}, 0, 0},
                                          &length, sizeof(length)}},
    };
    struct InfTensorRequest request = {sizeof(request), 2, 2, in, out};
    double start = 0;
    struct timespec now;
    if (!clock_gettime(CLOCK_MONOTONIC, &now))
        start = now.tv_sec + now.tv_nsec * 1e-9;
    if (InfRunTensorRequestA(stt->session, &request) != INF_OK ||
        out[0].tensor.info.rank != 3 || out[0].tensor.info.dimensions[0] != 1 ||
        out[0].tensor.info.dimensions[2] != STT_TOKENS || out[1].tensor.info.rank != 1 ||
        length <= 0 || length > out[0].tensor.info.dimensions[1])
        return -1;
    if (!clock_gettime(CLOCK_MONOTONIC, &now))
        printf("stt_inference_seconds=%.6f frames=%lu\n",
               now.tv_sec + now.tv_nsec * 1e-9 - start, (unsigned long)frames);

    /* Greedy CTC, as in the helper: best token per frame, collapse repeats,
       drop blanks; U+2581 starts a word. */
    size_t used = 0;
    unsigned previous = 0;
    int emitted = 0;
    for (int64_t frame = 0; frame < length; ++frame) {
        unsigned winner = 0;
        for (unsigned token = 1; token < STT_TOKENS; ++token)
            if (scores[frame][token] > scores[frame][winner])
                winner = token;
        if (winner && winner != previous) {
            const char *piece = stt->vocabulary[winner];
            if (!strncmp(piece, "\xe2\x96\x81", 3)) {
                piece += 3;
                if (emitted && used + 1 < capacity)
                    text[used++] = ' ';
            }
            size_t n = strlen(piece);
            if (used + n >= capacity)
                return -1;
            memcpy(text + used, piece, n);
            used += n;
            emitted |= n != 0;
        }
        previous = winner;
    }
    text[used] = 0;
    return emitted;
}

size_t voice_tts_render(struct VoiceSlot *tts, const char *path, int16_t *pcm, size_t capacity)
{
    float scales[3] = {0};
    int64_t tokens[TTS_IDS];
    FILE *input = fopen(path, "rb");
    if (!input)
        return 0;
    int header = fread(scales, sizeof(scales), 1, input) == 1;
    ULONG bytes = fread(tokens, 1, sizeof(tokens), input);
    int valid = header && bytes && bytes % sizeof(tokens[0]) == 0 && fgetc(input) == EOF &&
                !ferror(input);
    fclose(input);
    if (!valid)
        return 0;
    int64_t count = bytes / sizeof(tokens[0]);
    struct InfNamedTensor in[] = {
        {(CONST_STRPTR)"input", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 2, {1, (ULONG)count},
                                  bytes, 8}, tokens, bytes}},
        {(CONST_STRPTR)"input_lengths", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 1, {1}, 8, 8},
                                          &count, 8}},
        {(CONST_STRPTR)"scales", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 1, {3}, sizeof(scales), 4},
                                   scales, sizeof(scales)}},
    };
    struct InfNamedTensor out = {
        (CONST_STRPTR)"output", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 0, {0}, 0, 0},
                                 waveform, sizeof(waveform)}
    };
    struct InfTensorRequest request = {sizeof(request), 3, 1, in, &out};
    const struct InfTensorInfo *info = &out.tensor.info;
    if (InfRunTensorRequestA(tts->session, &request) != INF_OK || info->rank != 4 ||
        info->dimensions[0] != 1 || info->dimensions[1] != 1 || info->dimensions[2] != 1)
        return 0;
    ULONG samples = info->dimensions[3];
    if (!samples || samples > TTS_SAMPLES || samples > capacity ||
        info->bytes != samples * sizeof(float))
        return 0;
    /* Same conversion as piper-pcm: clamp, scale, round half away. */
    for (ULONG i = 0; i < samples; ++i) {
        float sample = waveform[i];
        if (!isfinite(sample))
            return 0;
        sample = sample > 1 ? 1 : sample < -1 ? -1 : sample;
        sample *= 32767;
        pcm[i] = (int16_t)(sample < 0 ? sample - 0.5f : sample + 0.5f);
    }
    return samples;
}

