"""Convert the single audited MNIST-12 fixture to ncnn FP32."""
import hashlib
from pathlib import Path
import struct
import sys

import numpy as np
import onnx

source, destination = map(Path, sys.argv[1:])
blob = source.read_bytes()
expected = "5c688690f8bacf667d4c2074af5ad0646ca328d7ab03eccf944a65b320171bdd"
if hashlib.sha256(blob).hexdigest() != expected:
    raise SystemExit("Unsupported model digest")
model = onnx.load_model_from_string(blob)
onnx.checker.check_model(model)
weights = {item.name: onnx.numpy_helper.to_array(item) for item in model.graph.initializer}

# NCHW flatten, symmetric padding for stride-one 5x5 convolution,
# and floor-sized max pooling. NCNN InnerProduct stores output-major weights.
graph = """7767517
9 9
Input           input  0 1 data 0=28 1=28 2=1
Convolution     conv1  1 1 data c1 0=8 1=5 4=2 5=1 6=200
ReLU            relu1  1 1 c1 r1
Pooling         pool1  1 1 r1 p1 0=0 1=2 2=2 5=1
Convolution     conv2  1 1 p1 c2 0=16 1=5 4=2 5=1 6=3200
ReLU            relu2  1 1 c2 r2
Pooling         pool2  1 1 r2 p2 0=0 1=3 2=3 5=1
Flatten         flat   1 1 p2 flat
InnerProduct    dense  1 1 flat logits 0=10 1=1 2=2560
"""
destination.mkdir(parents=True, exist_ok=True)
(destination / "mnist.param").write_bytes(graph.encode("ascii"))
with (destination / "mnist.bin").open("wb") as output:
    for kernel, bias in (
        (weights["Parameter5"], weights["Parameter6"]),
        (weights["Parameter87"], weights["Parameter88"]),
        (weights["Parameter193"].reshape(256, 10).T, weights["Parameter194"]),
    ):
        output.write(struct.pack("<I", 0))
        output.write(np.asarray(kernel, dtype="<f4").tobytes(order="C"))
        output.write(np.asarray(bias, dtype="<f4").tobytes(order="C"))
