"""Replay fixtures for the host/AROS fixed-window example models."""

import argparse
import ctypes
import json
from pathlib import Path
import tempfile
import wave

import numpy as np

from flite_replay import synthesize


def mfcc(signal, audio, norm):
    if norm["mode"] != "peak":
        raise ValueError("unsupported frontend normalization")
    signal = signal * (norm["target"] / max(np.max(np.abs(signal)), norm["floor"]))
    fft = audio["fft_length"]
    frames = np.lib.stride_tricks.sliding_window_view(signal, fft)[::audio["frame_step"]]
    spectrum = np.abs(np.fft.rfft(frames * np.hanning(fft + 1)[:-1])) ** 2

    def mel(hz):
        return np.log1p(hz / 700)

    bins = mel(np.fft.rfftfreq(fft, 1 / audio["sample_rate"]))[:, None]
    edges = np.linspace(mel(audio["mel_low_hz"]), mel(audio["mel_high_hz"]), audio["num_mels"] + 2)
    lower = (bins - edges[:-2]) / (edges[1:-1] - edges[:-2])
    upper = (edges[2:] - bins) / (edges[2:] - edges[1:-1])
    log_mel = np.log(spectrum @ np.maximum(0, np.minimum(lower, upper)) + 1e-6)
    sample = np.arange(audio["num_mels"])[:, None] + 0.5
    dct = 2 * np.cos(np.pi * sample * np.arange(audio["num_mfcc"]) / audio["num_mels"])
    values = log_mel @ dct
    return np.clip((values - values.mean()) / (values.std() + 1e-6), -3, 3)[None, :, :, None]


def speech(text, count, rate):
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp) / "sample.wav"
        synthesize("slt", path, text=text)
        with wave.open(str(path), "rb") as wav:
            if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, 16000):
                raise RuntimeError("unexpected Flite format")
            samples = np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2") / 32768.0
    # Diagnostic fixture generation only; no live resampler or accuracy claim.
    positions = np.arange(count) * 16000 / rate
    return np.interp(positions, np.arange(samples.size), samples, right=0)


def main():
    from tflite_runtime.interpreter import Interpreter

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model_directory", type=Path)
    parser.add_argument("output_directory", type=Path)
    parser.add_argument("prefix")
    parser.add_argument("--verify-frontend", type=Path)
    args = parser.parse_args()
    args.output_directory.mkdir(parents=True, exist_ok=True)
    meta = json.loads((args.model_directory / "metadata.json").read_text(encoding="utf-8"))
    model = Interpreter(model_path=str(args.model_directory / "model_int8.tflite"), num_threads=1)
    model.allocate_tensors()
    input_info, = model.get_input_details()
    output_info, = model.get_output_details()
    audio = meta["audio"]
    native = None
    if args.verify_frontend:
        native = ctypes.CDLL(str(args.verify_frontend.resolve())).voice_mfcc_44100
        native.argtypes = [
            np.ctypeslib.ndpointer(dtype=np.int16, flags="C_CONTIGUOUS"),
            np.ctypeslib.ndpointer(dtype=np.float32, flags="C_CONTIGUOUS"),
        ]
        native.restype = ctypes.c_int
    for label, text in (("silence", None), ("wake", b"Hey assistant"), ("other", b"The browser is ready")):
        pcm = (speech(text, audio["samples"], audio["sample_rate"]) if text
               else np.zeros(audio["samples"]))
        pcm = np.clip(np.rint(32768 * pcm), -32768, 32767).astype("<i2")
        (args.output_directory / f"{args.prefix}-{label}.pcm").write_bytes(pcm.tobytes())
        features = mfcc(pcm.astype(float) / 32768, audio, meta["input_norm"])
        if native:
            obtained = np.empty(features.shape, dtype=np.float32)
            if native(pcm, obtained) != 1 or not np.allclose(features, obtained, atol=1e-4, rtol=0):
                raise RuntimeError("C MFCC does not match the NumPy fixture")
            print(f"fixture={label} c_mfcc_max_abs_error={np.max(np.abs(features - obtained)):.9g}")
        scale, zero = input_info["quantization"]
        values = np.clip(np.rint(features / scale) + zero, -128, 127).astype(np.int8)
        model.set_tensor(input_info["index"], values)
        model.invoke()
        output_scale, output_zero = output_info["quantization"]
        scores = (model.get_tensor(output_info["index"]).astype(float) - output_zero) * output_scale
        dequantized = (values.astype(float) - zero) * scale
        (args.output_directory / f"{args.prefix}-{label}.f32").write_bytes(
            dequantized.transpose(0, 3, 1, 2).astype("<f4").tobytes())
        print(f"model={meta['label']} fixture={label} tflite_scores={scores.ravel().tolist()}")


if __name__ == "__main__":
    main()
