"""Report voice-model tensor contracts and operators without running the graph."""

import argparse
from collections import Counter
import hashlib
from pathlib import Path

import onnx


def operators(graph):
    for node in graph.node:
        yield node.domain or "ai.onnx", node.op_type
        for attr in node.attribute:
            if attr.type == onnx.AttributeProto.GRAPH:
                yield from operators(attr.g)
            if attr.type == onnx.AttributeProto.GRAPHS:
                for subgraph in attr.graphs:
                    yield from operators(subgraph)


def tensor(value):
    if not value.type.HasField("tensor_type"):
        return f"{value.name}: {value.type.WhichOneof('value')}"
    kind = value.type.tensor_type
    shape = [
        dimension.dim_value if dimension.HasField("dim_value") else dimension.dim_param or "?"
        for dimension in kind.shape.dim
    ] if kind.HasField("shape") else "unknown rank"
    return f"{value.name}: {onnx.TensorProto.DataType.Name(kind.elem_type)} {shape}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    args = parser.parse_args()
    with args.file.open("rb") as model_file:
        print(f"sha256={hashlib.file_digest(model_file, 'sha256').hexdigest()}")
    model = onnx.load(args.file, load_external_data=False)
    print("opsets=" + ", ".join(f"{item.domain or 'ai.onnx'}:{item.version}" for item in model.opset_import))
    initializer_names = {item.name for item in model.graph.initializer}
    for item in model.graph.input:
        if item.name not in initializer_names:
            print("input", tensor(item))
    for item in model.graph.output:
        print("output", tensor(item))
    for (domain, op), count in sorted(Counter(operators(model.graph)).items()):
        print(f"{domain}:{op} {count}")


if __name__ == "__main__":
    main()
