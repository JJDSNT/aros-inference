/* Bounded matched-SDK replay for hosted x86_64 (little-endian PCM16). */
#include "speex_aec.h"

#ifdef VOICE_REPLAY_AEC3
#include "aec3_engine.h"
#define ReplayEngine VoiceAec3
#define replay_engine_open voice_aec3_open
#define replay_engine_step voice_aec3_step
#define replay_engine_close voice_aec3_close
#else
#define ReplayEngine VoiceSpeexAec
#define replay_engine_open voice_speex_aec_open
#define replay_engine_step voice_speex_aec_step
#define replay_engine_close voice_speex_aec_close
#endif

#include <exec/memory.h>
#include <proto/exec.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int64_t now(clockid_t clock_id)
{
    struct timespec ts;
    if (clock_gettime(clock_id, &ts) != 0)
        return -1;
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

enum ReplayMode { PROCESS, BYPASS, UNBUFFERED_BYPASS, CHECK_TRANSITIONS };

static int check_transitions(struct ReplayEngine *engine, struct VoicePcm mic,
                             struct VoicePcm ref, int16_t *output)
{
    ref.first_sample += VOICE_AEC_FRAME;
    if (replay_engine_step(engine, &mic, &ref, output) != VOICE_AEC_INVALID)
        return 1;
    mic.first_sample = ref.first_sample;
    if (replay_engine_step(engine, &mic, &ref, output) != VOICE_AEC_RESET ||
        replay_engine_step(engine, &mic, &ref, output) != VOICE_AEC_INVALID)
        return 1;
    mic.first_sample = ref.first_sample = 0;
    mic.generation = ref.generation = 2;
    if (replay_engine_step(engine, &mic, &ref, output) != VOICE_AEC_RESET)
        return 1;
    mic.generation = ref.generation = 1;
    return replay_engine_step(engine, &mic, &ref, output) != VOICE_AEC_INVALID;
}

static int replay(FILE *capture_file, FILE *render_file, FILE *output_file, enum ReplayMode mode)
{
    int16_t capture[VOICE_AEC_FRAME], render[VOICE_AEC_FRAME], output[VOICE_AEC_FRAME];
    struct VoicePcm mic = {capture, VOICE_AEC_FRAME, VOICE_AEC_RATE, 1, 0};
    struct VoicePcm ref = {render, VOICE_AEC_FRAME, VOICE_AEC_RATE, 1, 0};
    IPTR free_before = AvailMem(MEMF_ANY);
    int bypass = mode == BYPASS || mode == UNBUFFERED_BYPASS;
    struct ReplayEngine *aec = bypass ? NULL : replay_engine_open();
    if (!bypass && !aec)
        return 1;
    IPTR free_open = AvailMem(MEMF_ANY);
    IPTR free_min = free_open;
    int64_t wall_start = now(CLOCK_MONOTONIC);
    int64_t cpu_start = now(CLOCK_THREAD_CPUTIME_ID);
    int64_t total = 0, maximum = 0;
    unsigned blocks = 0;
    IPTR first_capture = 0, first_render = 0, first_engine = 0, first_write = 0;
    int status = 1;
    for (;;) {
        size_t mic_bytes = fread(capture, 1, sizeof(capture), capture_file);
        if (!blocks)
            first_capture = AvailMem(MEMF_ANY);
        size_t ref_bytes = fread(render, 1, sizeof(render), render_file);
        if (!blocks)
            first_render = AvailMem(MEMF_ANY);
        if (!mic_bytes && !ref_bytes) {
            status = !blocks || ferror(capture_file) || ferror(render_file);
            break;
        }
        if (mic_bytes != sizeof(capture) || ref_bytes != sizeof(render))
            break;
        int64_t start = now(CLOCK_MONOTONIC);
        enum VoiceAecResult result = VOICE_AEC_OK;
        if (bypass)
            memcpy(output, capture, sizeof(output));
        else
            result = replay_engine_step(aec, &mic, &ref, output);
        int64_t end = now(CLOCK_MONOTONIC);
        if (result != VOICE_AEC_OK || start < 0 || end < start)
            break;
        if (!blocks)
            first_engine = AvailMem(MEMF_ANY);
        int64_t elapsed = end - start;
        total += elapsed;
        if (elapsed > maximum)
            maximum = elapsed;
        if (fwrite(output, 1, sizeof(output), output_file) != sizeof(output))
            break;
        IPTR free_current = AvailMem(MEMF_ANY);
        if (!blocks)
            first_write = free_current;
        if (free_current < free_min)
            free_min = free_current;
        ++blocks;
        mic.first_sample += VOICE_AEC_FRAME;
        ref.first_sample = mic.first_sample;
    }
    int64_t cpu_end = now(CLOCK_THREAD_CPUTIME_ID);
    int64_t wall_end = now(CLOCK_MONOTONIC);
    if (!status && mode == CHECK_TRANSITIONS) {
        status = check_transitions(aec, mic, ref, output);
        if (!status)
            puts("pairing, gap reset, restart and retired generation passed");
    }
    replay_engine_close(aec);
    IPTR free_close = AvailMem(MEMF_ANY);
    if (!status) {
        printf("blocks=%u wall_sum_us=%" PRId64 " wall_mean_us=%.2f wall_max_us=%" PRId64 "\n",
               blocks, total / 1000, (double)total / blocks / 1000, maximum / 1000);
        printf("replay_start_us=%" PRId64 " replay_end_us=%" PRId64 "\n",
               wall_start / 1000, wall_end / 1000);
        if (cpu_start >= 0 && cpu_end > cpu_start)
            printf("task_cpu_us=%" PRId64 "\n", (cpu_end - cpu_start) / 1000);
        else
            puts("task CPU sample unavailable or below accounting resolution");
        printf("guest_free_before=%lu open=%lu minimum=%lu closed=%lu\n",
               (unsigned long)free_before, (unsigned long)free_open,
               (unsigned long)free_min, (unsigned long)free_close);
        printf("guest_free_first_capture=%lu first_render=%lu first_engine=%lu first_write=%lu\n",
               (unsigned long)first_capture, (unsigned long)first_render,
               (unsigned long)first_engine, (unsigned long)first_write);
    }
    return status;
}

static IPTR stack_replay(IPTR capture, IPTR render, IPTR output, IPTR mode)
{
    return replay((FILE *)capture, (FILE *)render, (FILE *)output, (enum ReplayMode)mode);
}

int main(int argc, char **argv)
{
    if (argc != 4 && argc != 5)
        return 2;
    enum ReplayMode mode = PROCESS;
    if (argc == 5) {
        if (strcmp(argv[4], "--bypass") == 0)
            mode = BYPASS;
        else if (strcmp(argv[4], "--bypass-unbuffered") == 0)
            mode = UNBUFFERED_BYPASS;
        else if (strcmp(argv[4], "--transitions") == 0)
            mode = CHECK_TRANSITIONS;
        else
            return 2;
    }
    FILE *capture = fopen(argv[1], "rb");
    FILE *render = fopen(argv[2], "rb");
    FILE *output = fopen(argv[3], "wb");
    int status = 1;
    enum { PROBE_STACK_BYTES = 65536, STACK_MARK = 0xA5 };
    unsigned char *stack = AllocVec(PROBE_STACK_BYTES, MEMF_ANY);
    if (capture && render && output && stack &&
        (mode != UNBUFFERED_BYPASS || (!setvbuf(capture, NULL, _IONBF, 0) &&
                         !setvbuf(render, NULL, _IONBF, 0) &&
                         !setvbuf(output, NULL, _IONBF, 0)))) {
        memset(stack, STACK_MARK, PROBE_STACK_BYTES);
        struct StackSwapStruct swap = {stack, stack + PROBE_STACK_BYTES,
                                      stack + PROBE_STACK_BYTES};
        struct StackSwapArgs arguments = {{(IPTR)capture, (IPTR)render, (IPTR)output, (IPTR)mode}};
        status = (int)NewStackSwap(&swap, (APTR)stack_replay, &arguments);
        size_t untouched = 0;
        while (untouched < PROBE_STACK_BYTES && stack[untouched] == STACK_MARK)
            ++untouched;
        printf("stack_watermark_bytes=%lu stack_probe_bytes=%u\n",
               (unsigned long)(PROBE_STACK_BYTES - untouched), PROBE_STACK_BYTES);
    }
    IPTR before_stream_close = AvailMem(MEMF_ANY);
    if (capture)
        fclose(capture);
    IPTR capture_closed = AvailMem(MEMF_ANY);
    if (render)
        fclose(render);
    IPTR render_closed = AvailMem(MEMF_ANY);
    if (output && fclose(output))
        status = 1;
    IPTR output_closed = AvailMem(MEMF_ANY);
    if (!status)
        printf("guest_free_before_stream_close=%lu capture_closed=%lu render_closed=%lu output_closed=%lu\n",
               (unsigned long)before_stream_close, (unsigned long)capture_closed,
               (unsigned long)render_closed, (unsigned long)output_closed);
    if (stack)
        FreeVec(stack);
    return status;
}
