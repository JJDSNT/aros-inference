"""Package voice model fixtures and verify the reduced ORT configuration."""

import hashlib
import os
from pathlib import Path
import subprocess
import sys

ORT_PORT = Path(__file__).resolve().parents[2] / "ports/onnxruntime"


def manifest(path):
    return [line for line in path.read_text().splitlines() if line and not line.startswith("#")]


def package_model(model, output, profile):
    subprocess.run([
        sys.executable, "-m", "onnxruntime.tools.convert_onnx_models_to_ort",
        "--optimization_style", "Fixed", "--enable_type_reduction", "--output_dir",
        output, model,
    ], env=dict(os.environ, ORT_CONVERT_ONNX_MODELS_TO_ORT_OPTIMIZATION_LEVEL="basic"), check=True)
    if manifest(output / f"{model.stem}.required_operators_and_types.basic.config") != manifest(
            ORT_PORT / f"{profile}.config"):
        raise ValueError("Converted model differs from the native operator/type manifest")
    with (output / f"{model.stem}.basic.ort").open("rb") as stream:
        print(f"ort_package_sha256={hashlib.file_digest(stream, 'sha256').hexdigest()}", flush=True)
