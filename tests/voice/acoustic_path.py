"""Measure the host acoustic path (speakers -> microphone) outside AROS.

Usage: python3 tests/voice/acoustic_path.py RENDER_22050.pcm OUTDIR [RUNS]
       python3 tests/voice/acoustic_path.py --sweep OUTDIR LABEL [RUNS]

Plays the rendered reply (mono s16le at 22.05 kHz, the VO10 fixture) through
the RDPSink while recording RDPSource at 16 kHz, with one second of
silence before and after. Reports, per run, the delay of the echo (cross
correlation searched up to 2 s), the normalized correlation, and the level of
the microphone during playback against the silence before it. This separates
the Windows/RDP/WSLg path from the AROS probe: a long delay, a weak echo or
processing by the host shows here without AROS. Needs numpy.
"""
import subprocess
import sys
import time
import wave
from pathlib import Path

import numpy as np

RATE = 16000


def main():
    render_path, out = Path(sys.argv[1]), Path(sys.argv[2])
    runs = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    out.mkdir(parents=True, exist_ok=True)
    # The fixture is one short phrase; repeat it to about 6 s, as the probe does.
    phrase = np.fromfile(render_path, dtype="<i2")
    pcm = np.tile(phrase, max(1, int(6 * 22050 / len(phrase))))
    source = pcm.astype(np.float64)
    # Resample 22.05 -> 16 kHz (linear) for the reference.
    positions = np.arange(int(len(source) * RATE / 22050)) * 22050 / RATE
    render = np.interp(positions, np.arange(len(source)), source)
    wav = out / "render.wav"
    with wave.open(str(wav), "wb") as w:
        w.setparams((1, 2, 22050, 0, "NONE", "not compressed"))
        w.writeframes(pcm.tobytes())
    for run in range(1, runs + 1):
        capture = out / f"mic-{run}.pcm"
        with capture.open("wb") as f:
            recorder = subprocess.Popen(["parec", "--device", "RDPSource", "--raw", "--format=s16le",
                                         f"--rate={RATE}", "--channels=1"], stdout=f)
            time.sleep(1.0)
            started = time.monotonic()
            subprocess.run(["paplay", "--device", "RDPSink", str(wav)], check=True)
            played = time.monotonic() - started
            time.sleep(2.0)
            recorder.terminate()
            recorder.wait(timeout=5)
        mic = np.fromfile(capture, dtype="<i2").astype(np.float64)
        before = mic[: int(0.8 * RATE)]
        # Search the echo of the render from 0.5 s (playback start) to 2 s later.
        start = int(1.0 * RATE)
        best, best_delay = 0.0, 0
        window = render[: 3 * RATE]
        energy_r = np.sum(window ** 2)
        for delay in range(0, 3 * RATE, 16):
            segment = mic[start + delay - RATE // 2: start + delay - RATE // 2 + len(window)]
            if len(segment) < len(window):
                break
            e = np.sum(segment ** 2)
            if e <= 0:
                continue
            c = np.dot(segment, window) / np.sqrt(e * energy_r)
            if abs(c) > abs(best):
                best, best_delay = c, delay - RATE // 2
        during = mic[start + max(0, best_delay): start + max(0, best_delay) + len(render)]
        rms = lambda x: float(np.sqrt(np.mean(x ** 2))) if len(x) else 0.0
        level_db = 20 * np.log10(max(rms(during), 1e-9) / max(rms(before), 1e-9))
        print(f"run={run} delay_ms={best_delay / RATE * 1000:.0f} correlation={best:+.3f} "
              f"mic_rms_silence={rms(before):.1f} mic_rms_playback={rms(during):.1f} "
              f"playback_over_silence_db={level_db:.1f} paplay_seconds={played:.2f}")




def sweep(out, label, runs=2):
    """Play a logarithmic sweep and deconvolve the recording: delay, how
    much of the echo is a linear impulse response, and its level."""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    fs, seconds, f0, f1 = 22050, 4.0, 100.0, 7000.0
    t = np.arange(int(fs * seconds)) / fs
    k = np.log(f1 / f0)
    s = 0.3 * np.sin(2 * np.pi * f0 * seconds / k * (np.exp(t * k / seconds) - 1))
    s[:200] *= np.linspace(0, 1, 200)
    s[-200:] *= np.linspace(1, 0, 200)
    wav = out / "sweep.wav"
    with wave.open(str(wav), "wb") as w:
        w.setparams((1, 2, fs, 0, "NONE", "not compressed"))
        w.writeframes((s * 32767).astype("<i2").tobytes())
    ref = np.interp(np.arange(int(len(s) * RATE / fs)) * fs / RATE, np.arange(len(s)), s) * 32767
    for run in range(1, runs + 1):
        capture = out / f"{label}-sweep-{run}.pcm"
        with capture.open("wb") as f:
            recorder = subprocess.Popen(["parec", "--device", "RDPSource", "--raw", "--format=s16le",
                                         f"--rate={RATE}", "--channels=1"], stdout=f)
            time.sleep(1.0)
            subprocess.run(["paplay", "--device", "RDPSink", str(wav)], check=True)
            time.sleep(3.5)
            recorder.terminate()
            recorder.wait(timeout=5)
        mic = np.fromfile(capture, dtype="<i2").astype(np.float64)
        silence = mic[: int(0.8 * RATE)]
        n = 1 << int(np.ceil(np.log2(len(mic) + len(ref))))
        R, M = np.fft.rfft(ref, n), np.fft.rfft(mic, n)
        h = np.fft.irfft(M * np.conj(R) / (np.abs(R) ** 2 + 1e-3 * np.max(np.abs(R)) ** 2), n)
        h = h[: 4 * RATE]                       # responses within 4 s of the recording start
        peak = int(np.argmax(np.abs(h)))
        window = h[max(0, peak - int(0.01 * RATE)): peak + int(0.1 * RATE)]
        noise = np.concatenate([h[: max(1, peak - int(0.2 * RATE))], h[peak + int(0.5 * RATE):]])
        pnr = 10 * np.log10(np.max(np.abs(h)) ** 2 / max(np.mean(noise ** 2), 1e-30))
        # Linear part: echo predicted by the measured 110 ms response, against
        # what the microphone actually received while the sweep played.
        start = max(0, peak - int(0.01 * RATE))
        predicted = np.convolve(ref, window)[: len(mic) - start]
        actual = mic[start: start + len(predicted)]
        residual = actual - predicted
        linear_db = 10 * np.log10(np.sum(actual ** 2) / max(np.sum(residual ** 2), 1e-9))
        level_db = 20 * np.log10(np.sqrt(np.mean(actual ** 2)) / max(np.sqrt(np.mean(silence ** 2)), 1e-9))
        print(f"{label} run={run} delay_ms={(peak - RATE) / RATE * 1000:.0f} peak_to_noise_db={pnr:.1f} "
              f"echo_over_silence_db={level_db:.1f} linear_cancellable_db={linear_db:.1f}")


if __name__ == "__main__":
    # python3 acoustic_path.py --sweep OUTDIR LABEL [RUNS]
    if len(sys.argv) > 1 and sys.argv[1] == "--sweep":
        sweep(sys.argv[2], sys.argv[3], int(sys.argv[4]) if len(sys.argv) > 4 else 2)
    else:
        main()
