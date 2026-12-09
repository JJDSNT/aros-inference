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


def dc_notch_reference(samples):
    # Independent floating-point recurrence for the MDF input notch at 16 kHz.
    radius = 0.982
    denominator = radius**2 + 0.7 * (1 - radius)**2
    first = second = 0.0
    output = []
    for sample in samples:
        unscaled = first + sample
        first, second = second + 2 * (radius * unscaled - sample), sample - denominator * unscaled
        output.append(radius * unscaled)
    return output


def fixture(delay=240, change_delay=None):
    rng = random.Random(151)
    render = [rng.randrange(-7000, 7001) for _ in range(9 * RATE)]
    echo = []
    for i in range(len(render)):
        tap = change_delay if change_delay is not None and i >= 3 * RATE else delay
        echo.append((3 * render[i - tap] + render[i - tap - 221]) // 8 if i >= tap + 221 else 0)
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


def run(adapter, render, capture, engine="speex"):
    prefix = {"speex": "voice_speex_aec", "aec3": "voice_aec3"}[engine]
    open_engine = getattr(adapter, prefix + "_open")
    close_engine = getattr(adapter, prefix + "_close")
    open_engine.argtypes = []
    open_engine.restype = c.c_void_p
    close_engine.argtypes = [c.c_void_p]
    close_engine.restype = None
    step = getattr(adapter, prefix + "_step")
    step.argtypes = [c.c_void_p, c.POINTER(Pcm), c.POINTER(Pcm), c.POINTER(c.c_int16)]
    step.restype = c.c_int
    state = open_engine()
    if not state:
        raise RuntimeError(f"could not open {engine} adapter")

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
        close_engine(state)
    return samples, elapsed


def measure_latency(near, speech, control):
    stride = 8
    sparse = near[speech.start:speech.stop:stride]

    def gain(offset):
        return projection(sparse, control[speech.start + offset:speech.stop + offset:stride])

    latency = max(range(FRAME + 1), key=gain)
    return latency, gain(latency)


def score_delay(delay, latency, capture, clean, speech, output):
    window = RATE // 2
    series = []
    for start in range(window, 5 * RATE - window, window):
        end = start + window
        series.append(compare(capture[start:end], output[start + latency:end + latency]))
    qualifying = next((index for index in range(len(series) - 2)
                       if min(series[index:index + 3]) >= 10), None)
    convergence = "none" if qualifying is None else f"{(qualifying + 4) / 2:.1f}"
    aligned = output[speech.start + latency:speech.stop + latency]
    before = [actual - target for actual, target in zip(capture[speech], clean[speech])]
    after = [actual - target for actual, target in zip(aligned, clean[speech])]
    print(f"echo_delay_ms={delay * 1000 / RATE:.1f} first_three_windows_seconds={convergence} "
          f"final_three_over_10db={min(series[-3:]) >= 10} "
          f"double_talk_db={compare(before, after):.2f} near_gain={projection(clean[speech], aligned):.3f}")
    print("window_erle_db=" + ",".join(f"{value:.2f}" for value in series))


def run_delay_sweep(adapter, engine, path_change):
    _, _, near, speech = fixture()
    control, _ = run(adapter, [0] * len(near), near, engine)
    latency, gain = measure_latency(near, speech, control)
    print(f"engine={engine} output_delay_samples={latency} near_only_gain={gain:.3f}")
    if path_change:
        render, capture, _, _ = fixture(240, 1040)
        output, _ = run(adapter, render, capture, engine)
        width = RATE // 4
        values = [compare(capture[i:i + width], output[i + latency:i + width + latency])
                  for i in range(2 * RATE, 5 * RATE, width)]
        print("clock_contiguous delay_15_to_65_ms_at_3s erle_250ms_from_2s=" +
              ",".join(f"{value:.2f}" for value in values))
        return
    for delay in (0, 240, 1040, 2400):
        render, capture, clean, speech = fixture(delay)
        output, _ = run(adapter, render, capture, engine)
        score_delay(delay, latency, capture, clean, speech, output)
    print("pairing and transition checks passed on all runs")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--processed", type=Path, help="score raw PCM from an external replay")
    mode.add_argument("--adapter", type=Path, help="run the host SpeexDSP adapter")
    parser.add_argument("--export", type=Path, help="write paired PCM fixture for native replay")
    parser.add_argument("--diagnostic-delay", type=int, default=0,
                        help="also report speech diagnostics compensating an engine delay in samples")
    parser.add_argument("--near-only", type=Path,
                        help="calibrate the diagnostic delay from a separate zero-render run")
    parser.add_argument("--engine", choices=("speex", "aec3"), default="speex")
    parser.add_argument("--delay-sweep", action="store_true",
                        help="report convergence and speech preservation for several echo delays")
    parser.add_argument("--path-change", action="store_true",
                        help="measure recovery after a delay step without a stream reset")
    parser.add_argument("--echo-delay-samples", type=int, default=240,
                        help="select the first echo tap of a single fixture")
    args = parser.parse_args()
    if args.delay_sweep or args.path_change:
        if not args.adapter or args.export:
            parser.error("delay probes require an adapter and no fixture export")
        run_delay_sweep(c.CDLL(str(args.adapter.resolve())), args.engine, args.path_change)
        return
    if not 0 <= args.echo_delay_samples <= 2400:
        parser.error("echo delay outside the fixture range")
    render, capture, near, speech = fixture(args.echo_delay_samples)
    if args.export:
        args.export.mkdir(exist_ok=True)
        for name, samples in (("render", render), ("capture", capture), ("near", near)):
            (args.export / f"{name}.pcm").write_bytes(struct.pack(f"<{len(samples)}h", *samples))
    if args.adapter:
        adapter = c.CDLL(str(args.adapter.resolve()))
        observed, elapsed = run(adapter, render, capture, args.engine)
        near_only, _ = run(adapter, [0] * len(render), near, args.engine)
        print(f"near_only_projection_gain={projection(near[speech], near_only[speech]):.3f}")
        if args.engine == "speex":
            predicted = dc_notch_reference(near)
            print(f"notch_reference_projection_gain={projection(near[speech], predicted[speech]):.3f}")
            error = [actual - expected for actual, expected in zip(near_only[speech], predicted[speech])]
            print(f"near_only_notch_residual_rms={math.sqrt(power(error) / len(error)):.3f}")
        print(f"frames={len(observed) // FRAME} adapter_seconds={elapsed:.6f}")
        print("duplicate, misaligned pair, gap, restart and retired generation checked")
    else:
        observed = [sample for (sample,) in struct.iter_unpack("<h", args.processed.read_bytes())]
        if len(observed) != len(capture):
            raise RuntimeError("processed sample count differs from fixture")
    far_only = slice(3 * RATE, 5 * RATE)
    erle = compare(capture[far_only], observed[far_only])
    mixed, clean, filtered = capture[speech], near[speech], observed[speech]
    before = [actual - target for actual, target in zip(mixed, clean)]
    after = [actual - target for actual, target in zip(filtered, clean)]
    improvement = compare(before, after)
    gain = projection(clean, filtered)
    print(f"far_only_erle_db={erle:.2f}")
    print(f"double_talk_error_improvement_db={improvement:.2f} near_end_projection_gain={gain:.3f}")
    delay = args.diagnostic_delay
    if args.near_only:
        control = [sample for (sample,) in struct.iter_unpack("<h", args.near_only.read_bytes())]
        if len(control) != len(near) or len(near) - speech.stop < FRAME:
            parser.error("near-only control must match the fixture and leave a full trailing frame")
        delay, gain = measure_latency(near, speech, control)
        print(f"calibration_delay_samples={delay} near_only_gain={gain:.3f}")
    if delay:
        if delay < 0 or speech.stop + delay > len(observed):
            parser.error("diagnostic delay falls outside the fixture")
        delayed = observed[speech.start + delay:speech.stop + delay]
        delayed_error = [actual - target for actual, target in zip(delayed, clean)]
        print(f"diagnostic_delay_samples={delay} "
              f"improvement_db={compare(before, delayed_error):.2f} "
              f"near_end_gain={projection(clean, delayed):.3f}")
    if args.near_only:
        score_delay(args.echo_delay_samples, delay, capture, near, speech, observed)
    if not (erle >= 10 and improvement >= 3 and 0.75 <= gain <= 1.25):
        raise RuntimeError("synthetic fixture acceptance failed")


if __name__ == "__main__":
    main()
