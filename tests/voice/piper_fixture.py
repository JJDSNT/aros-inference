"""Prepare pinned Piper inputs and compare native PCM with the Linux reference."""

import argparse
import hashlib
import json
from pathlib import Path
import resource
import struct
import time
import wave

import numpy as np
import onnxruntime as ort
from piper import PiperVoice
from piper.config import PiperConfig

from ort_package import package_model
from piper_faber_host import PHRASES

RATE = 22050
CASES = ("1", "2", "3a", "3b", "fast", "slow", "repeat")


def prepare(model, config, output):
    package_model(model, output, "piper")
    start = time.perf_counter()
    options = ort.SessionOptions()
    options.intra_op_num_threads = options.inter_op_num_threads = 1
    voice = PiperVoice(
        config=PiperConfig.from_dict(json.loads(config.read_text(encoding="utf-8"))),
        session=ort.InferenceSession(str(model), sess_options=options,
                                     providers=["CPUExecutionProvider"]),
    )
    if voice.config.sample_rate != RATE:
        raise ValueError("Unexpected Faber sample rate")
    print(f"linux_setup_wall_seconds={time.perf_counter() - start:.6f}")
    ids = [[voice.phonemes_to_ids(sentence) for sentence in voice.phonemize(phrase)]
           for phrase in PHRASES]
    if [[len(sentence) for sentence in phrase] for phrase in ids] != [[31], [141], [79, 105]]:
        raise ValueError("Unexpected Faber phonemization")
    inputs = [ids[0][0], ids[1][0], *ids[2], ids[0][0], ids[0][0], ids[0][0]]
    for name, tokens, rate in zip(CASES, inputs, (1, 1, 1, 1, 0.5, 2, 1), strict=True):
        scales = np.array([0, rate, 0], dtype=np.float32)
        (output / f"{name}.in").write_bytes(struct.pack("<3f", *scales) +
                                            np.asarray(tokens, dtype="<i8").tobytes())
        start = time.perf_counter()
        waveform, = voice.session.run(None, {
            "input": np.asarray([tokens], dtype=np.int64),
            "input_lengths": np.asarray([len(tokens)], dtype=np.int64),
            "scales": scales,
        })
        elapsed = time.perf_counter() - start
        if (waveform.ndim != 4 or waveform.shape[:3] != (1, 1, 1) or
                waveform.dtype != np.float32 or not np.isfinite(waveform).all()):
            raise ValueError(f"Unexpected Linux waveform for {name}: {waveform.shape}")
        pcm = np.rint(np.clip(waveform, -1, 1) * 32767).astype("<i2")
        pcm.tofile(output / f"{name}.ref")
        print(f"case={name} linux_samples={pcm.size} linux_inference_wall_seconds={elapsed:.6f} "
              f"linux_pcm_sha256={hashlib.sha256(pcm.tobytes()).hexdigest()}")
    print(f"linux_peak_rss_kib={resource.getrusage(resource.RUSAGE_SELF).ru_maxrss}")


def compare(output, guest):
    lengths = {}
    for name in CASES:
        expected = np.fromfile(output / f"{name}.ref", dtype="<i2").astype(np.float64)
        pcm = np.fromfile(guest / f"{name}.pcm", dtype="<i2")
        if pcm.size != expected.size or not pcm.size:
            raise ValueError(f"Unexpected PCM length for {name}: {pcm.size} vs {expected.size}")
        lengths[name] = pcm.size
        actual = pcm.astype(np.float64)
        peak = np.max(np.abs(actual)) / 32767
        rms = np.sqrt(np.mean(actual ** 2)) / 32767
        error = np.sqrt(np.mean((actual - expected) ** 2))
        snr = 20 * np.log10(rms * 32767 / error) if error else float("inf")
        correlation = np.corrcoef(actual, expected)[0, 1]
        print(f"case={name} pcm=s16le/mono/{RATE} samples={pcm.size} peak={peak:.6f} rms={rms:.6f} "
              f"snr_db={snr:.2f} correlation={correlation:.7f} "
              f"pcm_sha256={hashlib.sha256(pcm.tobytes()).hexdigest()}", flush=True)
        if not (peak >= 0.01 and snr >= 30 and correlation >= 0.999):
            raise ValueError(f"PCM differs from Linux for {name}")
        with wave.open(str(output / f"{name}.native.wav"), "wb") as audio:
            audio.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            audio.writeframes(pcm.tobytes())
    if (lengths["fast"], lengths["1"], lengths["slow"]) != (12032, 20736, 37376):
        raise ValueError("Unexpected native output lengths at fixed token shape")
    if lengths["2"] != 70656 or lengths["3a"] + lengths["3b"] != 88576:
        raise ValueError("Unexpected native phrase lengths")
    if (guest / "1.pcm").read_bytes() != (guest / "repeat.pcm").read_bytes():
        raise ValueError("Native replay differs within the same session")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for command, arguments in (("prepare", ("model", "config", "output")),
                               ("compare", ("output", "guest"))):
        child = commands.add_parser(command)
        for arg in arguments:
            child.add_argument(arg, type=Path)
    args = vars(parser.parse_args())
    command = args.pop("command")
    (prepare if command == "prepare" else compare)(**args)


if __name__ == "__main__":
    main()
