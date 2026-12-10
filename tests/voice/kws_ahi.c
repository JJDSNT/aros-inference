/* Run both KWS models on the same live stream via inference.library. */
#include <proto/exec.h>
#include <proto/inference.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ahi_pcm_input.h"
#include "mfcc.h"

enum { window = VOICE_MFCC_SAMPLES, hop = window / 10, sessions = 3 };

struct Probe {
    struct Library *library;
    struct InfSession *session[sessions];
    struct InfTensorInfo input_info[2], output_info[2];
    int16_t samples[window];
    unsigned filled, generation, windows, gaps;
    uint64_t next;
};

static size_t load(const char *path, unsigned char *data, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    size_t n = fread(data, 1, capacity, file);
    if (fgetc(file) != EOF || ferror(file))
        n = 0;
    fclose(file);
    return n;
}

static int setup(struct Probe *probe, const char *const *paths)
{
    struct Library *InferenceBase = probe->library;
    const size_t capacity = 1024 * 1024;
    unsigned char *data = malloc(capacity);
    if (!data)
        return 1;
    int failed = 0;
    for (unsigned i = 0; i < 2 && !failed; ++i) {
        struct InfModel *model = NULL;
        size_t n = load(paths[i], data, capacity);
        struct InfTensorInfo *in = &probe->input_info[i], *out = &probe->output_info[i];
        failed = !n || InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                                    data, n, &model, NULL) != INF_OK;
        if (!failed)
            failed = InfGetTensorInfo(model, INF_INPUT, in) != INF_OK ||
                     InfGetTensorInfo(model, INF_OUTPUT, out) != INF_OK ||
                     in->element != INF_ELEMENT_FP32 || in->layout != INF_LAYOUT_NCHW ||
                     in->rank != 4 || in->dimensions[0] != 1 || in->dimensions[1] != 1 ||
                     in->dimensions[2] != 49 || in->dimensions[3] != 10 ||
                     out->element != INF_ELEMENT_FP32 || out->layout != INF_LAYOUT_NC ||
                     out->rank != 2 || out->dimensions[0] != 1 || out->dimensions[1] != 2 ||
                     InfCreateSession(model, &probe->session[i], NULL) != INF_OK ||
                     (!i && InfCreateSession(model, &probe->session[2], NULL) != INF_OK);
        if (model)
            failed |= InfReleaseModel(model) != INF_OK;
    }
    free(data);
    return failed;
}

static int64_t now_us(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC, &now) == 0 ?
        (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000 : -1;
}

static int evaluate(struct Probe *probe)
{
    struct Library *InferenceBase = probe->library;
    float features[VOICE_MFCC_FEATURES], scores[sessions][2];
    int64_t begin = now_us();
    if (begin < 0 || !voice_mfcc_44100(probe->samples, features))
        return 1;
    int64_t frontend = now_us();
    if (frontend < begin)
        return 1;
    int64_t limit = frontend;
    int64_t durations[sessions];
    for (unsigned i = 0; i < sessions; ++i) {
        unsigned model = i % 2;
        struct InfTensor in = {probe->input_info[model], features, sizeof(features)};
        struct InfTensor out = {probe->output_info[model], scores[i], sizeof(scores[i])};
        if (InfExecute(probe->session[i], &in, &out, NULL) != INF_OK)
            return 1;
        int64_t end = now_us();
        if (end < limit)
            return 1;
        durations[i] = end - limit;
        limit = end;
    }
    if (memcmp(scores[0], scores[2], sizeof(scores[0])))
        return 1;
    ++probe->windows;
    printf("end=%" PRIu64 " hey=%.6f helper=%.6f frontend_us=%" PRId64
           " inference_us=%" PRId64 ",%" PRId64 ",%" PRId64 " total_us=%" PRId64 "\n",
           probe->next, (double)scores[0][1], (double)scores[1][1],
           frontend - begin, durations[0], durations[1], durations[2], limit - begin);
    return 0;
}

static int consume(void *user, const struct VoicePcm *pcm)
{
    struct Probe *probe = user;
    if (!pcm->samples || pcm->rate != window || pcm->count != window / 50 ||
        !pcm->generation || pcm->first_sample > UINT64_MAX - pcm->count ||
        pcm->generation < probe->generation ||
        (pcm->generation == probe->generation && pcm->first_sample < probe->next))
        return 1;
    if (probe->generation &&
        (probe->generation != pcm->generation || probe->next != pcm->first_sample)) {
        ++probe->gaps;
        printf("gap expected=%" PRIu64 " resumed=%" PRIu64 "\n", probe->next, pcm->first_sample);
        probe->filled = 0;
    }
    probe->generation = pcm->generation;
    probe->next = pcm->first_sample + pcm->count;
    memcpy(probe->samples + probe->filled, pcm->samples, pcm->count * sizeof(*pcm->samples));
    probe->filled += pcm->count;
    if (probe->filled < window)
        return 0;
    if (evaluate(probe))
        return 1;
    memmove(probe->samples, probe->samples + hop, (window - hop) * sizeof(*pcm->samples));
    probe->filled -= hop;
    return 0;
}

int main(int argc, char **argv)
{
    int gap = argc == 5 && !strcmp(argv[4], "--gap");
    if (argc != 4 && !gap)
        return 2;
    char *end;
    unsigned long seconds = strtoul(argv[3], &end, 10);
    if (*end || !seconds || seconds > 300)
        return 2;
    static struct Probe probe;
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    if (!InferenceBase)
        return 1;
    probe.library = InferenceBase;
    const char *paths[] = {argv[1], argv[2]};
    int status = setup(&probe, paths);
    if (!status)
        status = ahi_pcm_run(window, seconds, gap, consume, &probe);
    unsigned released = 0;
    for (unsigned i = 0; i < sessions; ++i) {
        if (probe.session[i] && InfReleaseSession(probe.session[i]) == INF_OK)
            ++released;
    }
    CloseLibrary(InferenceBase);
    status |= released != sessions || !probe.windows || (gap && !probe.gaps);
    printf("windows=%u gaps=%u sessions_released=%u status=%d\n",
           probe.windows, probe.gaps, released, status);
    return status;
}
