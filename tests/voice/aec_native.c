/* Bounded matched-SDK replay for hosted x86_64 (little-endian PCM16). */
#include "speex_aec.h"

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

static int replay(FILE *capture_file, FILE *render_file, FILE *output_file)
{
    int16_t capture[VOICE_AEC_FRAME], render[VOICE_AEC_FRAME], output[VOICE_AEC_FRAME];
    struct VoicePcm mic = {capture, VOICE_AEC_FRAME, VOICE_AEC_RATE, 1, 0};
    struct VoicePcm ref = {render, VOICE_AEC_FRAME, VOICE_AEC_RATE, 1, 0};
    IPTR free_before = AvailMem(MEMF_ANY);
    struct VoiceSpeexAec *aec = voice_speex_aec_open();
    if (!aec)
        return 1;
    IPTR free_open = AvailMem(MEMF_ANY);
    IPTR free_min = free_open;
    int64_t cpu_start = now(CLOCK_THREAD_CPUTIME_ID);
    int64_t total = 0, maximum = 0;
    unsigned blocks = 0;
    int status = 1;
    for (;;) {
        size_t mic_bytes = fread(capture, 1, sizeof(capture), capture_file);
        size_t ref_bytes = fread(render, 1, sizeof(render), render_file);
        if (!mic_bytes && !ref_bytes) {
            status = !blocks || ferror(capture_file) || ferror(render_file);
            break;
        }
        if (mic_bytes != sizeof(capture) || ref_bytes != sizeof(render))
            break;
        int64_t start = now(CLOCK_MONOTONIC);
        enum VoiceAecResult result = voice_speex_aec_step(aec, &mic, &ref, output);
        int64_t end = now(CLOCK_MONOTONIC);
        if (result != VOICE_AEC_OK || start < 0 || end < start)
            break;
        int64_t elapsed = end - start;
        total += elapsed;
        if (elapsed > maximum)
            maximum = elapsed;
        if (fwrite(output, 1, sizeof(output), output_file) != sizeof(output))
            break;
        IPTR free_current = AvailMem(MEMF_ANY);
        if (free_current < free_min)
            free_min = free_current;
        ++blocks;
        mic.first_sample += VOICE_AEC_FRAME;
        ref.first_sample = mic.first_sample;
    }
    int64_t cpu_end = now(CLOCK_THREAD_CPUTIME_ID);
    voice_speex_aec_close(aec);
    IPTR free_close = AvailMem(MEMF_ANY);
    if (!status) {
        printf("blocks=%u wall_sum_us=%" PRId64 " wall_mean_us=%.2f wall_max_us=%" PRId64 "\n",
               blocks, total / 1000, (double)total / blocks / 1000, maximum / 1000);
        if (cpu_start >= 0 && cpu_end > cpu_start)
            printf("task_cpu_us=%" PRId64 "\n", (cpu_end - cpu_start) / 1000);
        else
            puts("task CPU sample unavailable or below accounting resolution");
        printf("guest_free_before=%lu open=%lu minimum=%lu closed=%lu\n",
               (unsigned long)free_before, (unsigned long)free_open,
               (unsigned long)free_min, (unsigned long)free_close);
    }
    return status;
}

static IPTR stack_replay(IPTR capture, IPTR render, IPTR output)
{
    return replay((FILE *)capture, (FILE *)render, (FILE *)output);
}

int main(int argc, char **argv)
{
    if (argc != 4)
        return 2;
    FILE *capture = fopen(argv[1], "rb");
    FILE *render = fopen(argv[2], "rb");
    FILE *output = fopen(argv[3], "wb");
    int status = 1;
    enum { PROBE_STACK_BYTES = 65536, STACK_MARK = 0xA5 };
    unsigned char *stack = AllocVec(PROBE_STACK_BYTES, MEMF_ANY);
    if (capture && render && output && stack) {
        memset(stack, STACK_MARK, PROBE_STACK_BYTES);
        struct StackSwapStruct swap = {stack, stack + PROBE_STACK_BYTES,
                                      stack + PROBE_STACK_BYTES};
        struct StackSwapArgs arguments = {{(IPTR)capture, (IPTR)render, (IPTR)output}};
        status = (int)NewStackSwap(&swap, (APTR)stack_replay, &arguments);
        size_t untouched = 0;
        while (untouched < PROBE_STACK_BYTES && stack[untouched] == STACK_MARK)
            ++untouched;
        printf("stack_watermark_bytes=%lu stack_probe_bytes=%u\n",
               (unsigned long)(PROBE_STACK_BYTES - untouched), PROBE_STACK_BYTES);
    }
    if (stack)
        FreeVec(stack);
    if (capture)
        fclose(capture);
    if (render)
        fclose(render);
    if (output && fclose(output))
        status = 1;
    return status;
}
