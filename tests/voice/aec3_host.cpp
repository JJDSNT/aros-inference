// WebRTC APM 1.3 comparison only. Reads the same paired PCM16LE as the
// SpeexDSP bench on little-endian hosts, using APM's 10 ms call cadence.
#include "modules/audio_processing/include/audio_processing.h"

#include <array>
#include <cstdint>
#include <fstream>

int main(int argc, char **argv)
{
    if (argc != 4)
        return 2;
    std::ifstream capture(argv[1], std::ios::binary);
    std::ifstream render(argv[2], std::ios::binary);
    std::ofstream filtered(argv[3], std::ios::binary);
    if (!capture || !render || !filtered)
        return 1;

    auto engine = webrtc::AudioProcessingBuilder().Create();
    if (!engine)
        return 1;
    webrtc::AudioProcessing::Config config;
    config.echo_canceller.enabled = true;
    config.echo_canceller.mobile_mode = false;
    config.echo_canceller.enforce_high_pass_filtering = false;
    engine->ApplyConfig(config);

    const webrtc::StreamConfig format(16000, 1);
    std::array<int16_t, 160> mic{}, ref{}, output{};
    constexpr auto block_bytes = sizeof(mic);
    for (;;) {
        capture.read(reinterpret_cast<char *>(mic.data()), block_bytes);
        render.read(reinterpret_cast<char *>(ref.data()), block_bytes);
        if (!capture.gcount() && !render.gcount() && capture.eof() && render.eof()) {
            filtered.close();
            return filtered ? 0 : 1;
        }
        if (!capture || !render ||
            engine->ProcessReverseStream(ref.data(), format, format, ref.data()) != 0 ||
            engine->set_stream_delay_ms(0) != 0 ||
            engine->ProcessStream(mic.data(), format, format, output.data()) != 0)
            return 1;
        filtered.write(reinterpret_cast<const char *>(output.data()), block_bytes);
        if (!filtered)
            return 1;
    }
}
