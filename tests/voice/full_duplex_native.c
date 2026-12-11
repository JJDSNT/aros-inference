/* Bounded AHI unit duplex and barge-in on a measured monitor route. */
#include "ahi_pcm_input.h"
#include "energy_vad.h"
#include "speex_aec.h"

#include <devices/ahi.h>
#include <exec/errors.h>
#include <math.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

enum { rate = VOICE_AEC_RATE, frame = VOICE_AEC_FRAME, duration = 8,
       capacity = rate * duration, calibration_blocks = 60, arm_block = 125 };
static int16_t render[capacity], raw[capacity], residual[capacity];

struct Stream {
    struct MsgPort *port;
    struct AHIRequest *request;
    int opened, pending;
};

static int open_stream(struct Stream *stream)
{
    stream->port = CreateMsgPort();
    if (stream->port)
        stream->request = (struct AHIRequest *)CreateIORequest(stream->port, sizeof(*stream->request));
    if (stream->request) {
        stream->request->ahir_Version = 4;
        stream->opened = !OpenDevice((CONST_STRPTR)AHINAME, 0,
                                    (struct IORequest *)stream->request, 0);
    }
    return stream->opened;
}

static void submit(struct Stream *stream, UWORD operation, int16_t *pcm, size_t samples)
{
    struct AHIRequest *request = stream->request;
    request->ahir_Std.io_Command = operation;
    request->ahir_Std.io_Data = pcm;
    request->ahir_Std.io_Length = samples * sizeof(*pcm);
    request->ahir_Type = AHIST_M16S;
    request->ahir_Frequency = rate;
    request->ahir_Volume = 0x10000;
    request->ahir_Position = 0x8000;
    stream->pending = 1;
    SendIO((struct IORequest *)request);
}

static int join_stream(struct Stream *stream, int abort)
{
    struct IORequest *request = (struct IORequest *)stream->request;
    if (abort && !CheckIO(request))
        AbortIO(request);
    int status = WaitIO(request);
    stream->pending = 0;
    return status;
}

static void close_stream(struct Stream *stream)
{
    if (stream->pending)
        join_stream(stream, 1);
    if (stream->opened)
        CloseDevice((struct IORequest *)stream->request);
    if (stream->request)
        DeleteIORequest((struct IORequest *)stream->request);
    if (stream->port)
        DeleteMsgPort(stream->port);
}

static int save(const char *path, const int16_t *pcm, size_t samples)
{
    FILE *file = fopen(path, "wb");
    if (!file)
        return 0;
    size_t written = fwrite(pcm, sizeof(*pcm), samples, file);
    return fclose(file) == 0 && written == samples;
}

static int load_render(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    enum { source_rate = 22050 };
    static int16_t source[2 * source_rate];
    size_t count = fread(source, sizeof(*source), sizeof(source) / sizeof(*source), file);
    int valid = count > source_rate && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!valid)
        return 0;
    size_t period = (count - 1) * rate / source_rate;
    for (size_t i = 0; i < capacity; ++i) {
        size_t fraction = (i % period) * source_rate;
        size_t index = fraction / rate;
        int weight = fraction % rate;
        render[i] = (source[index] * (rate - weight) + source[index + 1] * weight) / rate;
    }
    return save("SYS:render.pcm", render, capacity);
}

static int calibrate(void)
{
    enum { first = 1600, last = 4800, stride = 8, max_delay = 11200 };
    double render_energy = 0;
    for (int i = first; i < last; i += stride)
        render_energy += (double)render[i] * render[i];
    if (!render_energy)
        return -1;
    double best = 0;
    int best_delay = 0;
    for (int delay = 0; delay < max_delay; ++delay) {
        double cross = 0, energy = 0;
        for (int i = first; i < last; i += stride) {
            double sample = raw[i + delay];
            cross += sample * render[i];
            energy += sample * sample;
        }
        if (cross > 0 && energy > 0) {
            double score = cross * cross / (energy * render_energy);
            if (score > best) {
                best = score;
                best_delay = delay;
            }
        }
    }
    printf("echo_delay_samples=%d correlation=%.4f\n", best_delay, sqrt(best));
    return best >= 0.25 ? best_delay : -1;
}

static int filter(struct VoiceSpeexAec *aec, unsigned block, int delay, size_t played)
{
    int16_t reference[frame] = {0};
    size_t position = block * frame;
    for (size_t i = 0; i < frame; ++i)
        if (position + i >= (size_t)delay && position + i - delay < played)
            reference[i] = render[position + i - delay];
    struct VoicePcm mic = {raw + position, frame, rate, 1, position};
    struct VoicePcm ref = {reference, frame, rate, 1, position};
    return voice_speex_aec_step(aec, &mic, &ref, residual + position) == VOICE_AEC_OK;
}

struct Duplex {
    struct Stream *writer;
    struct VoiceSpeexAec *aec;
    struct VoiceEndpoint endpoint;
    size_t played;
    unsigned blocks, overlap, onset, after_abort, speech_blocks;
    int delay, barge;
};

/* On this monitor route, an echo-dominated frame loses most of its
 * energy after cancellation. Require the residual to retain at least
 * half the RMS as a second condition on the existing energy VAD. */
static int near_end_dominates(size_t position)
{
    uint64_t before = 0, after = 0;
    for (size_t i = position; i < position + frame; ++i) {
        int64_t mic = raw[i], clean = residual[i];
        before += mic * mic;
        after += clean * clean;
    }
    return after * 4 >= before;
}

static int consume(void *user, const struct VoicePcm *pcm)
{
    struct Duplex *run = user;
    unsigned block = run->blocks;
    if (block == capacity / frame)
        return 0;
    if (pcm->first_sample != block * frame || pcm->count != frame || pcm->rate != rate)
        return 1;
    if (!block)
        submit(run->writer, CMD_WRITE, render, capacity);
    int playing = run->writer->pending && !CheckIO((struct IORequest *)run->writer->request);
    memcpy(raw + block * frame, pcm->samples, frame * sizeof(*raw));
    ++run->blocks;
    run->overlap += playing;
    if (block + 1 == calibration_blocks) {
        run->delay = calibrate();
        if (run->delay < 0)
            return 1;
        for (unsigned previous = 0; previous < block; ++previous)
            if (!filter(run->aec, previous, run->delay, run->played))
                return 1;
    }
    if (run->delay >= 0 && !filter(run->aec, block, run->delay, run->played))
        return 1;
    if (block == arm_block) {
        if (!playing)
            return 1;
        puts("barge_armed=1");
        fflush(stdout);
    }
    if (run->onset)
        ++run->after_abort;
    if (block >= arm_block && playing && !run->onset) {
        struct VoicePcm clean = {residual + block * frame, frame, rate, 1, block * frame};
        voice_energy_vad_step(&run->endpoint, &clean);
        if (run->endpoint.active && !run->endpoint.quiet_frames &&
            near_end_dominates(block * frame))
            ++run->speech_blocks;
        else
            run->speech_blocks = 0;
        if (run->speech_blocks == 3) {
            run->onset = block;
            if (!run->barge) {
                printf("unexpected_echo_onset=%u\n", block);
                return 0;
            }
            int status = join_stream(run->writer, 1);
            run->played = run->writer->request->ahir_Std.io_Actual / sizeof(*render);
            printf("barge_block=%u playback_abort=%d played_samples=%lu submitted=%u\n",
                   block, status, (unsigned long)run->played, capacity);
            if (status != IOERR_ABORTED || !run->played || run->played >= capacity)
                return 1;
        }
    }
    return 0;
}

static int duplex(struct Stream *writer, struct VoiceSpeexAec *aec,
                  int barge, const char *raw_path, const char *residual_path)
{
    struct Duplex run = {.writer = writer, .aec = aec, .played = capacity,
                         .delay = -1, .barge = barge};
    int captured = !ahi_pcm_run(rate, duration, 0, consume, &run);
    int saved = save(raw_path, raw, run.blocks * frame) &&
                save(residual_path, residual, run.blocks * frame);
    if (writer->pending) {
        if (join_stream(writer, 0) || writer->request->ahir_Std.io_Actual != sizeof(render))
            return 0;
    }
    printf("capture_blocks=%u overlapping_blocks=%u after_onset_blocks=%u onset=%u\n",
           run.blocks, run.overlap, run.after_abort, run.onset);
    return captured && saved && run.overlap > calibration_blocks &&
           (barge ? run.after_abort >= 100 : !run.onset) &&
           (!barge || save("SYS:barge-speech.pcm", residual + (run.onset - 5) * frame,
                          (run.blocks - run.onset + 5) * frame));
}

int main(int argc, char **argv)
{
    if (argc != 5 || (strcmp(argv[1], "echo") && strcmp(argv[1], "barge")) || !load_render(argv[2]))
        return 20;
    struct Stream writer = {0};
    struct VoiceSpeexAec *aec = voice_speex_aec_open();
    int passed = aec && open_stream(&writer) &&
                 duplex(&writer, aec, !strcmp(argv[1], "barge"), argv[3], argv[4]);
    close_stream(&writer);
    voice_speex_aec_close(aec);
    if (passed)
        puts("duplex_closed=pass");
    return passed ? 0 : 20;
}
