"""Generate a dynamic INT64 graph and its offline-optimized ORT package."""
import argparse
from pathlib import Path

import onnx
from onnx import TensorProto, helper
from onnxruntime.tools.convert_onnx_models_to_ort import (
    OptimizationStyle,
    convert_onnx_models_to_ort,
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    output = parser.parse_args().output
    output.mkdir(parents=True, exist_ok=True)
    graph = helper.make_graph(
        [helper.make_node("Add", ["input", "delta"], ["output"])],
        "dynamic_int64",
        [helper.make_tensor_value_info("input", TensorProto.INT64, ["N"])],
        [helper.make_tensor_value_info("output", TensorProto.INT64, ["N"])],
        [helper.make_tensor("delta", TensorProto.INT64, [], [7])],
    )
    model = helper.make_model(graph, opset_imports=[helper.make_opsetid("", 13)], ir_version=8)
    onnx.checker.check_model(model)
    path = output / "dynamic-int64.onnx"
    onnx.save(model, path)
    convert_onnx_models_to_ort(
        path, output_dir=output, optimization_styles=[OptimizationStyle.Fixed],
        enable_type_reduction=True, target_platform="amd64",
    )


if __name__ == "__main__":
    main()
