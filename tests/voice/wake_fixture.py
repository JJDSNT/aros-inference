"""Make 16 kHz replay inputs for the hands-free wake word from the 44.1 kHz
KWS fixtures (one second each): lead silence, the clip, then tail silence,
as the audio process would capture them.

    python wake_fixture.py SOURCE.pcm OUTPUT.pcm [--lead SECONDS] [--tail SECONDS]
"""
import argparse
from pathlib import Path

import numpy as np

SOURCE_RATE, RATE = 44100, 16000


def resample(samples):
    """Band-limited resampling through the spectrum (the clip is short)."""
    count = round(len(samples) * RATE / SOURCE_RATE)
    spectrum = np.fft.rfft(samples.astype(np.float64))
    kept = count // 2 + 1
    result = np.fft.irfft(spectrum[:kept], count) * count / len(samples)
    return np.clip(np.round(result), -32768, 32767).astype("<i2")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--lead", type=float, default=0.5)
    parser.add_argument("--tail", type=float, default=1.5)
    args = parser.parse_args()
    clip = np.frombuffer(args.source.read_bytes(), "<i2")
    if len(clip) != SOURCE_RATE:
        raise ValueError(f"{args.source}: expected one second at {SOURCE_RATE} Hz")
    body = resample(clip)
    pcm = np.concatenate([np.zeros(round(args.lead * RATE), "<i2"), body,
                          np.zeros(round(args.tail * RATE), "<i2")])
    # Whole 20 ms blocks, as the audio process delivers them.
    pcm = pcm[: len(pcm) // 320 * 320]
    args.output.write_bytes(pcm.tobytes())
    print(f"{args.output.name} samples={len(pcm)} peak={int(np.abs(pcm).max())}")


if __name__ == "__main__":
    main()
