"""Convert a fixed-shape TFLite subset into an FP32 IFG1 experiment."""

import argparse
import hashlib
from pathlib import Path
import struct

import numpy as np
import tflite
from tflite_runtime.interpreter import Interpreter


def record(op, *args):
    return struct.pack("<11I", op, *args, *([0] * (10 - len(args))))


def init_options(cls, operator):
    options = operator.BuiltinOptions()
    if options is None:
        raise ValueError("missing operator options")
    parsed = cls()
    parsed.Init(options.Bytes, options.Pos)
    return parsed


def tensor(interpreter, details, index):
    values = interpreter.get_tensor(index)
    quant = details[index]["quantization_parameters"]
    scale, zero = quant["scales"], quant["zero_points"]
    if not scale.size or zero.size != scale.size:
        raise ValueError(f"expected quantized constant tensor {index}")
    axes = [1] * values.ndim
    axes[quant["quantized_dimension"]] = scale.size
    return (values.astype(np.float64) - zero.reshape(axes)) * scale.reshape(axes)


def shape(details, index):
    return [int(dim) for dim in details[index]["shape"]]


def padding(mode, inputs, outputs, kernel, stride):
    if mode == tflite.Padding.VALID:
        return 0, 0
    if mode != tflite.Padding.SAME:
        raise ValueError("unknown padding")
    total = max(0, (outputs - 1) * stride + kernel - inputs)
    return total // 2, total - total // 2


def activate(layers, activation):
    if activation == tflite.ActivationFunctionType.RELU:
        layers.append(record(5))
    elif activation != tflite.ActivationFunctionType.NONE:
        raise ValueError(f"unsupported fused activation {activation}")


def convert(model_path):
    raw = model_path.read_bytes()
    model = tflite.Model.GetRootAsModel(raw, 0)
    if model.SubgraphsLength() != 1:
        raise ValueError("expected a single fixed subgraph")
    graph = model.Subgraphs(0)
    interpreter = Interpreter(model_content=raw, experimental_preserve_all_tensors=True, num_threads=1)
    interpreter.allocate_tensors()
    declared_input, = interpreter.get_input_details()
    declared_output, = interpreter.get_output_details()
    details = {detail["index"]: detail for detail in interpreter.get_tensor_details()}
    current = int(declared_input["index"])
    batch, height, width, channels = shape(details, current)
    if batch != 1:
        raise ValueError("batch size must be one")
    interpreter.set_tensor(current, np.zeros((batch, height, width, channels), declared_input["dtype"]))
    interpreter.invoke()
    layers = []
    shape_only = set()
    for i in range(graph.OperatorsLength()):
        op = graph.Operators(i)
        builtin = model.OperatorCodes(op.OpcodeIndex()).BuiltinCode()
        inputs = op.InputsAsNumpy().tolist()
        target, = op.OutputsAsNumpy().tolist()

        if builtin == tflite.BuiltinOperator.SHAPE and inputs == [current]:
            shape_only.add(target)
            continue
        if builtin in (tflite.BuiltinOperator.STRIDED_SLICE, tflite.BuiltinOperator.PACK):
            if not any(source in shape_only for source in inputs) or any(
                    source not in shape_only and graph.Tensors(source).Buffer() == 0 for source in inputs):
                raise ValueError("unsupported shape expression")
            shape_only.add(target)
            continue
        if not inputs or inputs[0] != current:
            raise ValueError("operator breaks the serial graph")

        if builtin in (tflite.BuiltinOperator.CONV_2D, tflite.BuiltinOperator.DEPTHWISE_CONV_2D):
            _, h, w, c = shape(details, current)
            _, out_h, out_w, out_c = shape(details, target)
            depthwise = builtin == tflite.BuiltinOperator.DEPTHWISE_CONV_2D
            if depthwise:
                options = init_options(tflite.DepthwiseConv2DOptions, op)
                if options.DepthMultiplier() != 1 or out_c != c:
                    raise ValueError("unsupported depth multiplier")
            else:
                options = init_options(tflite.Conv2DOptions, op)
            if options.DilationWFactor() != 1 or options.DilationHFactor() != 1:
                raise ValueError("dilated convolution is unsupported")
            weights = tensor(interpreter, details, inputs[1])
            biases = tensor(interpreter, details, inputs[2])
            if depthwise:
                weights = weights.transpose(3, 0, 1, 2)
            else:
                weights = weights.transpose(0, 3, 1, 2)
            if weights.shape[:2] != (out_c, 1 if depthwise else c) or biases.shape != (out_c,):
                raise ValueError("unexpected convolution weights")
            _, _, kh, kw = weights.shape
            sw, sh = options.StrideW(), options.StrideH()
            pl, pr = padding(options.Padding(), w, out_w, kw, sw)
            pt, pb = padding(options.Padding(), h, out_h, kh, sh)
            layers.append(record(1, out_c, kw, kh, sw, sh, pl, pr, pt, pb, c if depthwise else 1)
                          + weights.astype("<f4").tobytes() + biases.astype("<f4").tobytes())
            activate(layers, options.FusedActivationFunction())
        elif builtin == tflite.BuiltinOperator.AVERAGE_POOL_2D:
            options = init_options(tflite.Pool2DOptions, op)
            if options.Padding() != tflite.Padding.VALID:
                raise ValueError("IFG1 only supports unpadded average pooling")
            layers.append(record(2, 0, options.FilterWidth(), options.FilterHeight(),
                                 options.StrideW(), options.StrideH()))
            activate(layers, options.FusedActivationFunction())
        elif builtin == tflite.BuiltinOperator.RESHAPE:
            batch_in, h, w, c = shape(details, current)
            if (batch_in, h, w) != (1, 1, 1) or shape(details, target) != [1, c]:
                raise ValueError("reshape would require a layout permutation")
            if len(inputs) != 2 or (inputs[1] not in shape_only and graph.Tensors(inputs[1]).Buffer() == 0):
                raise ValueError("reshape requires a fixed shape expression")
            layers.append(record(3))
        elif builtin == tflite.BuiltinOperator.FULLY_CONNECTED:
            options = init_options(tflite.FullyConnectedOptions, op)
            if options.WeightsFormat() != tflite.FullyConnectedOptionsWeightsFormat.DEFAULT:
                raise ValueError("unsupported dense weight packing")
            weights = tensor(interpreter, details, inputs[1])
            biases = tensor(interpreter, details, inputs[2])
            if weights.shape != (shape(details, target)[1], shape(details, current)[1]):
                raise ValueError("unsupported dense tensor shape")
            layers.append(record(4, weights.shape[0]) + weights.astype("<f4").tobytes()
                          + biases.astype("<f4").tobytes())
            activate(layers, options.FusedActivationFunction())
        elif builtin == tflite.BuiltinOperator.SOFTMAX:
            if init_options(tflite.SoftmaxOptions, op).Beta() != 1:
                raise ValueError("IFG1 softmax requires beta 1")
            layers.append(record(6))
        else:
            raise ValueError(f"unsupported TFLite operation {builtin}")
        current = target

    if current != declared_output["index"]:
        raise ValueError("wrong graph output")
    return b"IFG1" + struct.pack("<4I", width, height, channels, len(layers)) + b"".join(layers)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    artifact = convert(args.model)
    args.output.write_bytes(artifact)
    print(f"source_sha256={hashlib.sha256(args.model.read_bytes()).hexdigest()}")
    print(f"ifg_size={len(artifact)} ifg_sha256={hashlib.sha256(artifact).hexdigest()}")


if __name__ == "__main__":
    main()
