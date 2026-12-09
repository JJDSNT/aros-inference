#include "energy_vad.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static int check_sessions(void)
{
    int16_t tone[VOICE_VAD_FRAME];
    for (size_t i = 0; i < VOICE_VAD_FRAME; ++i)
        tone[i] = 1000;
    struct VoiceEndpoint first = {0}, second = {0};
    struct VoicePcm block = {tone, VOICE_VAD_FRAME, VOICE_VAD_RATE, 1, 0};
    if (voice_energy_vad_step(&first, &block) != ONSET || voice_energy_vad_step(&second, &block) != ONSET)
        return 1;
    block.generation = 2;
    if (voice_energy_vad_step(&first, &block) != GAP)
        return 1;
    block.first_sample = VOICE_VAD_FRAME;
    if (voice_energy_vad_step(&first, &block) != ONSET)
        return 1;
    block.generation = 1;
    if (voice_energy_vad_step(&first, &block) != INVALID ||
        voice_energy_vad_step(&second, &block) != NO_EVENT ||
        voice_energy_vad_step(&second, &block) != INVALID)
        return 1;
    block.first_sample = VOICE_VAD_FRAME * 3;
    if (voice_energy_vad_step(&second, &block) != GAP)
        return 1;
    block.rate = 8000;
    if (voice_energy_vad_step(&first, &block) != INVALID)
        return 1;
    puts("independent sessions, discontinuities and rate rejection passed");
    return 0;
}

static int replay(FILE *file)
{
    struct VoiceEndpoint vad = {0};
    int16_t samples[VOICE_VAD_FRAME];
    unsigned char bytes[VOICE_VAD_FRAME * 2];
    struct VoicePcm block = {samples, VOICE_VAD_FRAME, VOICE_VAD_RATE, 1, 0};
    const char *names[] = {"", "onset", "end", "gap"};
    size_t count;
    while ((count = fread(bytes, 1, sizeof(bytes), file)) == sizeof(bytes)) {
        for (size_t i = 0; i < VOICE_VAD_FRAME; ++i) {
            int value = bytes[2 * i] | ((int)bytes[2 * i + 1] << 8);
            samples[i] = (int16_t)(value < 32768 ? value : value - 65536);
        }
        enum Event event = voice_energy_vad_step(&vad, &block);
        if (event == INVALID)
            return 1;
        if (event != NO_EVENT)
            printf("%s %" PRIu64 "\n", names[event], block.first_sample);
        block.first_sample = vad.next_sample;
    }
    if (count || ferror(file)) {
        fputs("incomplete or unreadable PCM frame\n", stderr);
        return 1;
    }
    printf("samples %" PRIu64 "\n", block.first_sample);
    return ferror(stdout) ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--check") == 0)
        return check_sessions();
    if (argc != 3 || strcmp(argv[1], "energy-v1") != 0) {
        fputs("usage: replay energy-v1 <mono-pcm16le-16k-file>\n", stderr);
        return 2;
    }
    FILE *file = fopen(argv[2], "rb");
    if (!file) {
        perror(argv[2]);
        return 1;
    }
    int status = replay(file);
    fclose(file);
    return status;
}
