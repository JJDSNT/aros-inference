#include "mfcc.h"

#include <math.h>
#include <stdlib.h>

enum { FFT = 1024, BINS = FFT / 2 + 1, MELS = 40, COEFFICIENTS = 10, HOP = 882 };
static const double pi = 3.14159265358979323846;

struct Scratch {
    double real[FFT], imag[FFT], hann[FFT];
    double cosine[FFT / 2], sine[FFT / 2];
    double melfrac[BINS], basis[COEFFICIENTS][MELS];
    int melbin[BINS];
    double values[VOICE_MFCC_FEATURES];
};

static double mel(double hz)
{
    return log1p(hz / 700);
}

static void prepare(struct Scratch *work)
{
    const double low = mel(20);
    const double step = (mel(8000) - low) / (MELS + 1);
    for (unsigned i = 0; i < FFT; ++i)
        work->hann[i] = (1 - cos(2 * pi * i / FFT)) / 2;
    for (unsigned i = 0; i < FFT / 2; ++i) {
        work->cosine[i] = cos(-2 * pi * i / FFT);
        work->sine[i] = sin(-2 * pi * i / FFT);
    }
    for (unsigned i = 0; i < BINS; ++i) {
        double position = (mel((double)i * VOICE_MFCC_SAMPLES / FFT) - low) / step;
        int bin = (int)floor(position);
        work->melbin[i] = bin;
        work->melfrac[i] = position - bin;
    }
    for (unsigned j = 0; j < COEFFICIENTS; ++j)
        for (unsigned i = 0; i < MELS; ++i)
            work->basis[j][i] = 2 * cos(pi * (i + 0.5) * j / MELS);
}

static void fft_frame(struct Scratch *work, const int16_t *pcm, double gain)
{
    unsigned reverse = 0;
    for (unsigned index = 0; index < FFT; ++index) {
        work->real[reverse] = (pcm[index] * gain) * work->hann[index];
        work->imag[reverse] = 0;
        unsigned bit = FFT >> 1;
        while (bit && (reverse & bit)) {
            reverse ^= bit;
            bit >>= 1;
        }
        reverse ^= bit;
    }

    for (unsigned width = 2; width <= FFT; width *= 2) {
        const unsigned half = width / 2;
        const unsigned step = FFT / width;
        for (unsigned base = 0; base < FFT; base += width) {
            for (unsigned i = 0; i < half; ++i) {
                unsigned a = base + i, b = a + half;
                double c = work->cosine[i * step], s = work->sine[i * step];
                double real = c * work->real[b] - s * work->imag[b];
                double imag = s * work->real[b] + c * work->imag[b];
                work->real[b] = work->real[a] - real;
                work->imag[b] = work->imag[a] - imag;
                work->real[a] += real;
                work->imag[a] += imag;
            }
        }
    }
}

static void frame_features(struct Scratch *work, double *features)
{
    double bands[MELS] = {0};
    for (unsigned i = 1; i < BINS; ++i) {
        int bin = work->melbin[i];
        double fraction = work->melfrac[i];
        double power = work->real[i] * work->real[i] + work->imag[i] * work->imag[i];
        if (bin >= 1 && bin <= MELS)
            bands[bin - 1] += power * (1 - fraction);
        if (bin >= 0 && bin < MELS)
            bands[bin] += power * fraction;
    }
    for (unsigned i = 0; i < MELS; ++i)
        bands[i] = log(bands[i] + 1e-6);
    for (unsigned j = 0; j < COEFFICIENTS; ++j) {
        double value = 0;
        for (unsigned i = 0; i < MELS; ++i)
            value += bands[i] * work->basis[j][i];
        features[j] = value;
    }
}

int voice_mfcc_44100(const int16_t samples[VOICE_MFCC_SAMPLES],
                     float features[VOICE_MFCC_FEATURES])
{
    if (!samples || !features)
        return 0;
    struct Scratch *work = malloc(sizeof(*work));
    if (!work)
        return 0;

    int peak = 0;
    for (unsigned i = 0; i < VOICE_MFCC_SAMPLES; ++i) {
        int value = abs((int)samples[i]);
        if (value > peak)
            peak = value;
    }
    double gain = 0.9 / fmax(peak, 32768 * 0.001);
    prepare(work);
    unsigned count = 0;
    for (unsigned i = 0; i + FFT <= VOICE_MFCC_SAMPLES; i += HOP) {
        fft_frame(work, samples + i, gain);
        frame_features(work, work->values + count);
        count += COEFFICIENTS;
    }

    double mean = 0, variance = 0;
    for (unsigned i = 0; i < count; ++i)
        mean += work->values[i];
    mean /= count;
    for (unsigned i = 0; i < count; ++i) {
        double delta = work->values[i] - mean;
        variance += delta * delta;
    }
    double scale = sqrt(variance / count) + 1e-6;
    for (unsigned i = 0; i < count; ++i)
        features[i] = (float)fmin(3, fmax(-3, (work->values[i] - mean) / scale));
    free(work);
    return 1;
}
