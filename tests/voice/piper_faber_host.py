"""Reference scores and audio from the pinned Piper Faber pt-BR artifact."""

import argparse
import hashlib
import importlib.metadata
import json
from pathlib import Path
import resource
import time
import wave

import numpy as np
import onnxruntime as ort
from piper import PiperVoice
from piper.config import PiperConfig

PHRASES = (
    "Olá, mundo.",
    "A voz do AROS pode ser usada por diferentes aplicações.",
    "São três horas e vinte minutos. A temperatura está em vinte e dois graus.",
)


def probe_output_binding(voice, scales):
    sentence, = voice.phonemize(PHRASES[0])
    ids = voice.phonemes_to_ids(sentence)
    feeds = {
        "input": np.asarray([ids], dtype=np.int64),
        "input_lengths": np.asarray([len(ids)], dtype=np.int64),
        "scales": scales,
    }
    expected, = voice.session.run(None, feeds)
    time_axis, = [axis for axis, length in enumerate(expected.shape) if length > 1]
    for capacity in (expected.size, expected.size // 2):
        shape = list(expected.shape)
        shape[time_axis] = capacity
        output = np.empty(shape, dtype=np.float32)
        binding = voice.session.io_binding()
        for name, tensor in feeds.items():
            binding.bind_cpu_input(name, tensor)
        binding.bind_ortvalue_output("output", ort.OrtValue.ortvalue_from_numpy(output))
        try:
            voice.session.run_with_iobinding(binding)
        except (ValueError, RuntimeError, ort.capi.onnxruntime_pybind11_state.Fail) as error:
            if capacity == expected.size or "shape" not in str(error).lower():
                raise
            print(f"caller_output_samples={capacity} expected_samples={expected.size} rejected_shape")
        else:
            if capacity != expected.size or not np.array_equal(expected, output):
                raise RuntimeError("unexpected caller-buffer behavior")
            print(f"caller_output_samples={capacity} exact_output_match")


def synthesize(voice, phrase, scales):
    sentences = voice.phonemize(phrase)
    if not sentences:
        raise RuntimeError("phonemizer returned no sentences")
    audio = []
    lengths = []
    first_audio = None
    start = time.perf_counter()
    for sentence in sentences:
        ids = voice.phonemes_to_ids(sentence)
        if not 1 <= len(ids) <= 256:
            raise RuntimeError(f"reference phoneme budget exceeded: {len(ids)}")
        waveform, = voice.session.run(None, {
            "input": np.asarray([ids], dtype=np.int64),
            "input_lengths": np.asarray([len(ids)], dtype=np.int64),
            "scales": scales,
        })
        if waveform.dtype != np.float32 or waveform.ndim != 4:
            raise RuntimeError(f"unexpected synthesis tensor: {waveform.shape} {waveform.dtype}")
        if not 0 < waveform.size <= 22050 * 20 or not np.isfinite(waveform).all():
            raise RuntimeError("invalid reference waveform")
        if first_audio is None:
            first_audio = time.perf_counter() - start
        audio.append(waveform.reshape(-1))
        lengths.append(len(ids))
    return np.concatenate(audio), lengths, first_audio, time.perf_counter() - start


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("config", type=Path)
    parser.add_argument("--wav-dir", type=Path)
    parser.add_argument("--buffer-probe", action="store_true")
    args = parser.parse_args()

    for artifact in (args.model, args.config):
        with artifact.open("rb") as stream:
            print(f"{artifact.name}_sha256={hashlib.file_digest(stream, 'sha256').hexdigest()}")
    print(f"piper={importlib.metadata.version('piper-tts')} ort={ort.__version__} numpy={np.__version__}")

    options = ort.SessionOptions()
    options.intra_op_num_threads = 1
    options.inter_op_num_threads = 1
    start = time.perf_counter()
    config = PiperConfig.from_dict(json.loads(args.config.read_text(encoding="utf-8")))
    voice = PiperVoice(config=config, session=ort.InferenceSession(
        str(args.model), sess_options=options, providers=["CPUExecutionProvider"]))
    load_seconds = time.perf_counter() - start
    if voice.config.sample_rate != 22050:
        raise RuntimeError("unexpected Faber sample rate")
    print(f"sample_rate={voice.config.sample_rate} setup_seconds={load_seconds:.6f}")

    # Zero stochastic scales for a repeatable comparison without patching the graph.
    reference_scales = np.asarray([0.0, 1.0, 0.0], dtype=np.float32)
    for index, phrase in enumerate(PHRASES, 1):
        audio, lengths, first_audio, elapsed = synthesize(voice, phrase, reference_scales)
        pcm = np.rint(np.clip(audio, -1, 1) * 32767).astype("<i2").tobytes()
        if np.max(np.abs(audio)) < 0.01:
            raise RuntimeError("unexpected near-silent output")
        print(f"phrase={index} ids={lengths} samples={audio.size} first_audio_seconds={first_audio:.6f} "
              f"rtf={elapsed * 22050 / audio.size:.6f} pcm_sha256={hashlib.sha256(pcm).hexdigest()}")
        if args.wav_dir:
            args.wav_dir.mkdir(exist_ok=True)
            with wave.open(str(args.wav_dir / f"faber-{index}.wav"), "wb") as wav:
                wav.setparams((1, 2, 22050, 0, "NONE", "not compressed"))
                wav.writeframes(pcm)
        if index == 1:
            repeat, repeat_lengths, *_ = synthesize(voice, phrase, reference_scales)
            if lengths != repeat_lengths or not np.array_equal(audio, repeat):
                raise RuntimeError("deterministic replay differs")
            print("exact_repeat=passed")

    fast, fast_ids, *_ = synthesize(voice, PHRASES[0], np.asarray([0.0, 0.5, 0.0], dtype=np.float32))
    slow, slow_ids, *_ = synthesize(voice, PHRASES[0], np.asarray([0.0, 2.0, 0.0], dtype=np.float32))
    if fast_ids != slow_ids or fast.size >= slow.size:
        raise RuntimeError("expected output length to depend on rate at fixed input shape")
    print(f"fixed_phoneme_shape={fast_ids} samples_at_scales_0.5_and_2={fast.size},{slow.size}")
    if args.buffer_probe:
        probe_output_binding(voice, reference_scales)
    print(f"process_peak_rss_kib={resource.getrusage(resource.RUSAGE_SELF).ru_maxrss}")


if __name__ == "__main__":
    main()
