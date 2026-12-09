"""Probe a pinned trained KWS graph using quantized feature tensors."""

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from tflite_runtime.interpreter import Interpreter


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model_directory", type=Path)
    args = parser.parse_args()
    weights = args.model_directory / "model_int8.tflite"
    manifest = args.model_directory / "metadata.json"
    metadata = json.loads(manifest.read_text(encoding="utf-8"))
    model = Interpreter(model_path=str(weights), num_threads=1)
    model.allocate_tensors()
    model_input, = model.get_input_details()
    model_output, = model.get_output_details()
    contract = metadata["tflite_io"]
    shape = model_input["shape"].tolist()
    if shape != [1, 49, 10, 1] or shape != contract["input_shape"]:
        raise RuntimeError(f"unsupported model input shape {shape}")
    for name, detail in (("input", model_input), ("output", model_output)):
        scale, zero = detail["quantization"]
        if detail["dtype"] != np.int8 or scale <= 0 or zero != contract[f"{name}_zero_point"] or not np.isclose(scale, contract[f"{name}_scale"]):
            raise RuntimeError(f"{name} quantization mismatch")

    print(f"model={metadata['label']} sha256={hashlib.sha256(weights.read_bytes()).hexdigest()}")
    print(f"metadata_sha256={hashlib.sha256(manifest.read_bytes()).hexdigest()}")
    ramp = np.linspace(-3, 3, 490, dtype=np.float32).reshape(shape)
    for name, features in (("zero", np.zeros(shape, dtype=np.float32)), ("ramp", ramp)):
        scale, zero = model_input["quantization"]
        quantized = np.clip(np.rint(features / scale) + zero, -128, 127).astype(np.int8)
        model.set_tensor(model_input["index"], quantized)
        model.invoke()
        values = model.get_tensor(model_output["index"]).ravel()
        if values.size != 2:
            raise RuntimeError("unexpected number of scores")
        scale, zero = model_output["quantization"]
        probabilities = (values.astype(np.float32) - zero) * scale
        print(f"case={name} quantized_scores={values.tolist()} scores={probabilities.tolist()}")


if __name__ == "__main__":
    main()
