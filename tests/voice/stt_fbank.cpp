/* File replay frontend for mono PCM16 at 16 kHz. */
#include "kaldi-native-fbank/csrc/online-feature.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>
#ifdef __AROS__
#include <exec/memory.h>
#include <proto/exec.h>
#endif

int main(int argc, char **argv)
{
    constexpr size_t rate = 16000;
    if (argc != 3)
        return 2;
#ifdef __AROS__
    const ULONG free_before = AvailMem(MEMF_ANY);
#endif
    FILE *input = std::fopen(argv[1], "rb");
    if (!input)
        return 1;
    std::vector<uint8_t> bytes(rate * 20 * 2);
    size_t size = std::fread(bytes.data(), 1, bytes.size(), input);
    bool valid = size && !(size % 2) && std::fgetc(input) == EOF && !std::ferror(input);
    std::fclose(input);
    if (!valid)
        return 1;
    std::vector<float> samples(size / 2);
    for (size_t i = 0; i < samples.size(); ++i) {
        int value = bytes[2 * i] | (bytes[2 * i + 1] << 8);
        if (value >= 32768)
            value -= 65536;
        samples[i] = value / 32768.0f;
    }
    knf::FbankOptions options;
    options.frame_opts.dither = 0;
    options.frame_opts.snip_edges = false;
    options.mel_opts.num_bins = 80;
    options.mel_opts.use_slaney_mel_scale = false;
    auto begin = std::chrono::steady_clock::now();
    knf::OnlineFbank fbank(options);
    fbank.AcceptWaveform(rate, samples.data(), samples.size());
    fbank.InputFinished();
    auto elapsed = std::chrono::steady_clock::now() - begin;
    FILE *out = std::fopen(argv[2], "wb");
    if (!out)
        return 1;
    const int frames = fbank.NumFramesReady();
    bool written = frames > 0;
    for (int frame = 0; written && frame < frames; ++frame)
        written = std::fwrite(fbank.GetFrame(frame), sizeof(float), 80, out) == 80;
    written &= std::fclose(out) == 0;
    std::printf("samples=%lu frames=%d feature_bytes=%lu frontend_us=%lld\n",
                (unsigned long)samples.size(), frames, (unsigned long)(frames * 80 * sizeof(float)),
                (long long)std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
#ifdef __AROS__
    std::printf("guest_free_before=%lu guest_free_with_features=%lu\n",
                (unsigned long)free_before, (unsigned long)AvailMem(MEMF_ANY));
#endif
    return !written;
}
