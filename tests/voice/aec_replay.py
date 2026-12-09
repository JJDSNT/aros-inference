"""Evaluate paired SpeexDSP replay using a known echo path and Flite speech."""

import argparse
import ctypes as c
import math
from pathlib import Path
import random
import struct
import tempfile
import time
import wave

from flite_replay import FRAME, RATE, synthesize


class Pcm(c.Structure):
    _fields_ = [
        ("samples", c.POINTER(c.c_int16)),
        ("count", c.c_size_t),
        ("rate", c.c_uint32),
        ("generation", c.c_uint32),
        ("first_sample", c.c_uint64),
    ]


def power(samples):
    return sum(sample * sample for sample in samples)


def compare(reference, observed):
    return 10 * math.log10(power(reference) / max(1, power(observed)))


def projection(reference, observed):
    return sum(actual * target for actual, target in zip(observed, reference)) / power(reference)


def fixture():
    rng = random.Random(151)
    render = [rng.randrange(-7000, 7001) for _ in range(9 * RATE)]
    echo = [
        (3 * render[i - 240] + render[i - 461]) // 8 if i >= 461 else 0
        for i in range(len(render))
    ]
    near = [0] * len(render)
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "near.wav"
        synthesize("slt", path)
        with wave.open(str(path), "rb") as source:
            if (source.getnchannels(), source.getsampwidth(), source.getframerate()) != (1, 2, RATE):
                raise RuntimeError("incompatible near-end fixture format")
            speech = [value // 2 for (value,) in struct.iter_unpack("<h", source.readframes(source.getnframes()))]
        start = 5 * RATE
        near[start:start + len(speech)] = speech
    capture = [left + right for left, right in zip(echo, near)]
    if any(abs(sample) > 32767 for sample in capture):
        raise RuntimeError("fixture clipped")
    return render, capture, near, slice(start, start + len(speech))


def run(adapter, render, capture):
    adapter.voice_speex_aec_open.argtypes = []
    adapter.voice_speex_aec_open.restype = c.c_void_p
    adapter.voice_speex_aec_close.argtypes = [c.c_void_p]
    adapter.voice_speex_aec_close.restype = None
    step = adapter.voice_speex_aec_step
    step.argtypes = [c.c_void_p, c.POINTER(Pcm), c.POINTER(Pcm), c.POINTER(c.c_int16)]
    step.restype = c.c_int
    state = adapter.voice_speex_aec_open()
    if not state:
        raise RuntimeError("could not open SpeexDSP adapter")

    frame = c.c_int16 * FRAME
    render_block, capture_block, output = frame(), frame(), frame()
    playback = Pcm(render_block, FRAME, RATE, 1, 0)
    microphone = Pcm(capture_block, FRAME, RATE, 1, 0)
    samples = []
    elapsed = 0.0
    try:
        for start in range(0, len(render), FRAME):
            playback.first_sample = microphone.first_sample = start
            render_block[:] = render[start:start + FRAME]
            capture_block[:] = capture[start:start + FRAME]
            begin = time.perf_counter()
            result = step(state, c.byref(microphone), c.byref(playback), output)
            elapsed += time.perf_counter() - begin
            if result != 0:
                raise RuntimeError(f"valid paired frame rejected at {start}: {result}")
            samples.extend(output)

        def expect(code):
            result = step(state, c.byref(microphone), c.byref(playback), output)
            if result != code:
                raise RuntimeError(f"expected {code}, got {result}")

        expect(-1)  # Duplicate frame.
        playback.first_sample = len(render)
        microphone.first_sample = len(render) + FRAME
        expect(-1)  # Mismatched pair.
        playback.first_sample = microphone.first_sample
        expect(1)  # Missing block resets the filter.
        playback.first_sample = microphone.first_sample = 0
        playback.generation = microphone.generation = 2
        expect(1)  # New generation resets the filter.
        playback.generation = microphone.generation = 1
        expect(-1)  # Late pair from a retired generation.
    finally:
        adapter.voice_speex_aec_close(state)
    return samples, elapsed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("adapter", type=Path)
    args = parser.parse_args()
    render, capture, near, speech = fixture()
    adapter = c.CDLL(str(args.adapter.resolve()))
    observed, elapsed = run(adapter, render, capture)
    near_only, _ = run(adapter, [0] * len(render), near)
    far_only = slice(3 * RATE, 5 * RATE)
    erle = compare(capture[far_only], observed[far_only])
    mixed, clean, filtered = capture[speech], near[speech], observed[speech]
    before = [actual - target for actual, target in zip(mixed, clean)]
    after = [actual - target for actual, target in zip(filtered, clean)]
    improvement = compare(before, after)
    gain = projection(clean, filtered)
    control_gain = projection(clean, near_only[speech])
    print(f"far_only_erle_db={erle:.2f}")
    print(f"double_talk_error_improvement_db={improvement:.2f} near_end_projection_gain={gain:.3f}")
    print(f"near_only_projection_gain={control_gain:.3f}")
    print(f"frames={len(observed) // FRAME} adapter_seconds={elapsed:.6f}")
    print("duplicate, misaligned pair, gap, restart and retired generation checked")
    if not (erle >= 10 and improvement >= 3 and 0.75 <= gain <= 1.25):
        raise RuntimeError("synthetic fixture acceptance failed")


if __name__ == "__main__":
    main()
