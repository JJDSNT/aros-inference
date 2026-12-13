#include <proto/exec.h>
#include <proto/inference.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfcc.h"
#include "voice-wake.h"

enum { window = VOICE_MFCC_SAMPLES, hop = window / 10, source_rate = 16000 };

struct VoiceWake {
    struct Library *library;
    struct InfSession *session;
    struct InfTensorInfo input, output;
    int16_t samples[window];
    unsigned filled, run, needed, windows, positive;
    float threshold, peak;
    char phrase[64];
    uint64_t next;   /* expected position of the next 16 kHz sample */
    double phase;    /* position of the next 44.1 kHz sample between previous and current */
    int16_t previous;
    int primed;
};

static double setting(const char *name, double fallback, double low, double high)
{
    const char *value = getenv(name);
    char *end;
    double number = value ? strtod(value, &end) : fallback;
    return !value || end == value || number < low || number > high ? fallback : number;
}

/* The value of "key" in a flat descriptor, copied without quotes; 0 when
 * absent. Strings hold no quotes or escapes (the writer refuses them). */
static int field(const char *text, const char *key, char *value, size_t size)
{
    char pattern[40];
    snprintf(pattern, sizeof(pattern), "\"%s\":", key);
    const char *at = strstr(text, pattern);
    if (!at)
        return 0;
    at += strlen(pattern);
    while (*at == ' ')
        ++at;
    const char *end;
    if (*at == '"')
        end = strchr(++at, '"');
    else
        end = at + strcspn(at, ",\n}");
    if (!end || (size_t)(end - at) >= size)
        return 0;
    memcpy(value, at, end - at);
    value[end - at] = 0;
    return 1;
}

/* Read the descriptor next to the model. 1 read, 0 absent, -1 invalid. */
static int describe(struct VoiceWake *wake, const char *model)
{
    char path[160], text[1024], value[64];
    size_t length = strlen(model);
    if (length < 4 || length + 2 > sizeof(path) || strcmp(model + length - 4, ".ifg"))
        return 0;
    snprintf(path, sizeof(path), "%.*s.json", (int)(length - 4), model);
    FILE *file = fopen(path, "r");
    if (!file)
        return 0;
    size_t size = fread(text, 1, sizeof(text) - 1, file);
    fclose(file);
    text[size] = 0;
    if (!field(text, "format", value, sizeof(value)) || strcmp(value, "aros-wake-1") ||
        !field(text, "frontend", value, sizeof(value)) || strcmp(value, "mfcc10-44100-1s-v1")) {
        fprintf(stderr, "Wake descriptor %s: unsupported format or frontend\n", path);
        return -1;
    }
    if (field(text, "positive_index", value, sizeof(value)))
        wake->positive = (unsigned)strtoul(value, NULL, 10);
    if (field(text, "threshold", value, sizeof(value)))
        wake->threshold = (float)strtod(value, NULL);
    if (field(text, "windows", value, sizeof(value)))
        wake->needed = (unsigned)strtoul(value, NULL, 10);
    field(text, "phrase", wake->phrase, sizeof(wake->phrase));
    if (wake->positive > 1 || !(wake->threshold > 0 && wake->threshold <= 1) || !wake->needed ||
        wake->needed > 10) {
        fprintf(stderr, "Wake descriptor %s: invalid policy\n", path);
        return -1;
    }
    return 1;
}

const char *voice_wake_phrase(const struct VoiceWake *wake)
{
    return wake->phrase;
}

struct VoiceWake *voice_wake_open(struct Library *inference, const char *path)
{
    struct Library *InferenceBase = inference;
    /* Read only while loading: the worker keeps no buffer for it, since its
       memory counts against the admission of the language model. */
    enum { capacity = 1024 * 1024 };
    FILE *file = fopen(path, "rb");
    unsigned char *data = file ? malloc(capacity) : NULL;
    size_t size = data ? fread(data, 1, capacity, file) : 0;
    int failed = !size || fgetc(file) != EOF || ferror(file);
    if (file)
        fclose(file);
    struct VoiceWake *wake = failed ? NULL : calloc(1, sizeof(*wake));
    if (!wake) {
        free(data);
        return NULL;
    }
    wake->library = inference;
    wake->positive = 1;
    wake->threshold = 0.8f;
    wake->needed = 2;
    if (describe(wake, path) < 0) {
        free(data);
        free(wake);
        return NULL;
    }
    wake->threshold = (float)setting("VoiceWakeThreshold", wake->threshold, 0.05, 1.0);
    wake->needed = (unsigned)setting("VoiceWakeWindows", wake->needed, 1, 10);
    struct InfModel *model = NULL;
    failed = InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32, data, size, &model,
                          NULL) != INF_OK;
    if (!failed)
        failed = InfGetTensorInfo(model, INF_INPUT, &wake->input) != INF_OK ||
                 InfGetTensorInfo(model, INF_OUTPUT, &wake->output) != INF_OK ||
                 wake->input.element != INF_ELEMENT_FP32 || wake->input.rank != 4 ||
                 wake->input.dimensions[2] * wake->input.dimensions[3] != VOICE_MFCC_FEATURES ||
                 wake->output.element != INF_ELEMENT_FP32 || wake->output.rank != 2 ||
                 wake->output.dimensions[1] != 2 ||
                 InfCreateSession(model, &wake->session, NULL) != INF_OK;
    /* The session keeps the model alive. */
    if (model && InfReleaseModel(model) != INF_OK)
        failed = 1;
    free(data);
    if (failed) {
        voice_wake_close(wake);
        return NULL;
    }
    printf("wake_model=%s phrase=%s threshold=%.2f windows=%u\n", path,
           *wake->phrase ? wake->phrase : "(unknown)", (double)wake->threshold, wake->needed);
    return wake;
}

void voice_wake_reset(struct VoiceWake *wake)
{
    wake->filled = 0;
    wake->run = 0;
    wake->primed = 0;
    wake->phase = 0;
    wake->peak = 0;
}

float voice_wake_peak(const struct VoiceWake *wake)
{
    return wake->peak;
}

static int evaluate(struct VoiceWake *wake)
{
    struct Library *InferenceBase = wake->library;
    float features[VOICE_MFCC_FEATURES], scores[2];
    if (!voice_mfcc_44100(wake->samples, features))
        return -1;
    struct InfTensor in = {wake->input, features, sizeof(features)};
    struct InfTensor out = {wake->output, scores, sizeof(scores)};
    if (InfExecute(wake->session, &in, &out, NULL) != INF_OK)
        return -1;
    ++wake->windows;
    float score = scores[wake->positive];
    if (score > wake->peak)
        wake->peak = score;
    wake->run = score >= wake->threshold ? wake->run + 1 : 0;
    if (wake->run >= wake->needed) {
        printf("wake=detected score=%.6f windows=%u\n", (double)score, wake->windows);
        fflush(stdout);
        return 1;
    }
    return 0;
}

int voice_wake_feed(struct VoiceWake *wake, const int16_t *samples, size_t count, uint64_t first)
{
    if (wake->primed && first != wake->next)
        voice_wake_reset(wake);
    wake->next = first + count;
    const double step = (double)source_rate / window; /* 16 kHz samples per 44.1 kHz sample */
    for (size_t i = 0; i < count; ++i) {
        int16_t current = samples[i];
        if (!wake->primed) {
            wake->previous = current;
            wake->primed = 1;
            continue;
        }
        /* Linear interpolation between previous and current. */
        while (wake->phase < 1.0) {
            double value = wake->previous + (current - wake->previous) * wake->phase;
            wake->samples[wake->filled++] = (int16_t)value;
            wake->phase += step;
            if (wake->filled == window) {
                int status = evaluate(wake);
                if (status)
                    return status;
                memmove(wake->samples, wake->samples + hop, (window - hop) * sizeof(int16_t));
                wake->filled -= hop;
            }
        }
        wake->phase -= 1.0;
        wake->previous = current;
    }
    return 0;
}

void voice_wake_close(struct VoiceWake *wake)
{
    if (!wake)
        return;
    struct Library *InferenceBase = wake->library;
    if (wake->session)
        InfReleaseSession(wake->session);
    free(wake);
}
