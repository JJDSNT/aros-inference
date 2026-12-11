"""Prepare the locked VO6 fixtures and compare native outputs to Linux."""

import argparse
import hashlib
import os
import re
import resource
import subprocess
import sys
import time
import wave
from pathlib import Path

import numpy as np
import onnxruntime as ort

from jvscribe_host import decode_ctc, features, read_symbols

ROOT = Path(__file__).resolve().parents[2]
ORT_PORT = ROOT / "ports/onnxruntime"
SAMPLES = {
    "a": ("7bd9b024a10f4c3bb6f8f6e00e34d67b294388f2b91af99fa0c8ce4890cd489d",
          94, 22, "olá mundo"),
    "b": ("633dc5d6c4679b5bbefb9c11ef5ac2e4a3e3b26f00dd7cbf661a8797f6071907",
          320, 78, "a voz do arus pode ser usada por diferentes aplicações"),
}


def verify_hash(path, expected):
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError(f"Unexpected SHA-256 for {path}")


def manifest(path):
    return [line for line in path.read_text().splitlines() if line and not line.startswith("#")]


def prepare(model, audio_model, audio_config, output):
    subprocess.run([
        sys.executable, "-m", "onnxruntime.tools.convert_onnx_models_to_ort",
        "--optimization_style", "Fixed", "--enable_type_reduction", "--output_dir",
        output, model,
    ], env=dict(os.environ, ORT_CONVERT_ONNX_MODELS_TO_ORT_OPTIMIZATION_LEVEL="basic"), check=True)
    if manifest(output / f"{model.stem}.required_operators_and_types.basic.config") != manifest(
            ORT_PORT / "jvscribe.config"):
        raise ValueError("Converted JVscribe model differs from the native operator/type manifest")
    with (output / f"{model.stem}.basic.ort").open("rb") as stream:
        print(f"ort_package_sha256={hashlib.file_digest(stream, 'sha256').hexdigest()}", flush=True)

    # Recreate the prior synthetic controls through the existing host reference.
    subprocess.run([
        sys.executable, ROOT / "tests/voice/piper_faber_host.py",
        audio_model, audio_config, "--wav-dir", output,
    ], check=True)
    for index, (name, (digest, _, _, _)) in enumerate(SAMPLES.items(), 1):
        pcm = output / f"{name}.pcm"
        subprocess.run([
            "ffmpeg", "-v", "error", "-nostdin", "-y", "-i", output / f"faber-{index}.wav",
            "-ac", "1", "-ar", "16000", "-f", "s16le", pcm,
        ], check=True)
        verify_hash(pcm, digest)
        with wave.open(str(output / f"{name}.wav"), "wb") as audio:
            audio.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
            audio.writeframes(pcm.read_bytes())


def compare(model, tokens, sample, work, guest):
    _, frames, valid, expected = SAMPLES[sample]
    fbank = features(work / f"{sample}.wav")
    native_features = np.fromfile(guest / f"{sample}.f32", dtype="<f4").reshape(-1, 80)
    native_scores = np.fromfile(guest / f"{sample}.scores", dtype="<f4").reshape(-1, 500)
    native_log = (guest / f"{sample}.ort.log").read_text()
    lengths = re.search(r"feature_frames=(\d+) allocated_score_frames=(\d+) valid_score_frames=(\d+)",
                        native_log)
    if (not lengths or tuple(map(int, lengths.groups())) != (frames, valid, valid)
            or "short_buffer_atomic=pass" not in native_log):
        raise ValueError(f"Unexpected guest graph result: {native_log}")
    if "library=pass" in native_log:
        transcript = re.search(r"^native_transcript=(.+)$", native_log, re.MULTILINE)
        if not transcript or transcript.group(1) != expected:
            raise ValueError(f"Unexpected native transcript: {native_log}")
    if native_features.shape != (frames, 80) or native_scores.shape != (valid, 500):
        raise ValueError("Unexpected native tensor shapes")
    if not np.isfinite(native_features).all() or not np.isfinite(native_scores).all():
        raise ValueError("Non-finite native output")
    feature_error = float(np.max(np.abs(fbank - native_features)))
    if feature_error > 0.001:
        raise ValueError(f"Unexpected fbank error: {feature_error}")

    opts = ort.SessionOptions()
    opts.intra_op_num_threads = opts.inter_op_num_threads = 1
    opts.enable_cpu_mem_arena = opts.enable_mem_pattern = False
    opts.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_BASIC
    start = time.perf_counter()
    cpu_start = time.process_time()
    session = ort.InferenceSession(str(model), sess_options=opts, providers=["CPUExecutionProvider"])
    setup = time.perf_counter() - start
    setup_cpu = time.process_time() - cpu_start
    symbols = read_symbols(tokens)
    # The native short-buffer control also executes one graph run before timing.
    session.run(["log_probs", "log_probs_len"],
                {"x": native_features[None], "x_lens": np.asarray([frames], dtype=np.int64)})
    for label, x in (("native_features", native_features), ("linux_features", fbank)):
        start = time.perf_counter()
        cpu_start = time.process_time()
        scores, lengths = session.run(["log_probs", "log_probs_len"],
                                      {"x": x[None], "x_lens": np.asarray([len(x)], dtype=np.int64)})
        elapsed = time.perf_counter() - start
        cpu_elapsed = time.process_time() - cpu_start
        if lengths.tolist() != [valid] or scores.shape != (1, valid, 500):
            raise ValueError("Unexpected Linux tensor shapes or valid length")
        scores = scores[0]
        if not np.isfinite(scores).all():
            raise ValueError("Non-finite Linux scores")
        error = float(np.max(np.abs(scores - native_scores)))
        mismatches = int(np.count_nonzero(np.argmax(scores, axis=1) != np.argmax(native_scores, axis=1)))
        text = decode_ctc(scores, valid, symbols)
        native_text = decode_ctc(native_scores, valid, symbols)
        print(f"sample={sample} reference={label} feature_max_abs={feature_error:.8g} "
              f"score_max_abs={error:.8g} argmax_mismatches={mismatches} transcript={native_text!r} "
              f"linux_setup_wall_seconds={setup:.6f} linux_setup_cpu_seconds={setup_cpu:.6f} "
              f"linux_inference_wall_seconds={elapsed:.6f} linux_inference_cpu_seconds={cpu_elapsed:.6f} "
              f"linux_peak_rss_kib={resource.getrusage(resource.RUSAGE_SELF).ru_maxrss}", flush=True)
        if native_text != text or text != expected or mismatches:
            raise ValueError(f"Transcript or frame argmax differs for sample {sample}: {text!r}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    for name, function, paths in (
            ("prepare", prepare, ("model", "audio_model", "audio_config", "output")),
            ("compare", compare, ("model", "tokens", "sample", "work", "guest"))):
        command = commands.add_parser(name)
        for path in paths:
            command.add_argument(path, choices=SAMPLES if path == "sample" else None,
                                 type=str if path == "sample" else Path)
        command.set_defaults(function=function, arguments=paths)
    args = parser.parse_args()
    args.function(*(getattr(args, arg) for arg in args.arguments))


if __name__ == "__main__":
    main()
