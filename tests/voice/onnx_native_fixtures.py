"""Export small typed controls from actual Faber and JVscribe ONNX graphs."""

import argparse
from pathlib import Path
import struct

import numpy as np
import onnx
from onnx import TensorProto, helper, numpy_helper
import onnxruntime as ort
from piper import PiperVoice
from piper.config import PiperConfig

from jvscribe_host import features
import json


def session(model):
    options = ort.SessionOptions()
    options.intra_op_num_threads = options.inter_op_num_threads = 1
    return ort.InferenceSession(model, sess_options=options, providers=["CPUExecutionProvider"])


def export_gather(path, config, directory):
    model = onnx.load(path)
    node, = [node for node in model.graph.node if node.op_type == "Gather" and "input" in node.input]
    table, = [value for value in model.graph.initializer if value.name == node.input[0]]
    values = numpy_helper.to_array(table)
    rows, width = values.shape
    graph = helper.make_graph(
        [node], "gather-control",
        [helper.make_tensor_value_info(node.input[1], TensorProto.INT64, ["B", "T"])],
        [helper.make_tensor_value_info(node.output[0], TensorProto.FLOAT, ["B", "T", width])],
        [table],
    )
    reference = session(helper.make_model(graph, ir_version=model.ir_version,
                                          opset_imports=model.opset_import).SerializeToString())
    voice = PiperVoice(config=PiperConfig.from_dict(json.loads(config.read_text())), session=reference)
    for index, phrase in enumerate(("Olá.", "Olá, mundo.")):
        sentence, = voice.phonemize(phrase)
        tokens = np.asarray([voice.phonemes_to_ids(sentence)], dtype="<i8")
        expected, = reference.run(None, {node.input[1]: tokens})
        data = struct.pack("<3I", rows, width, tokens.size) + values.astype("<f4").tobytes()
        (directory / f"gather-{index}.bin").write_bytes(data + tokens.tobytes() + expected.astype("<f4").tobytes())
        print(f"faber_gather vocabulary={rows} width={width} tokens={tokens.size} values={expected.size}")


def export_matmul(path, wav, directory):
    model = onnx.load(path)
    node, = [node for node in model.graph.node if node.name == "/ctc_output/1/MatMul_quant"]
    weights, = [value for value in model.graph.initializer if value.name == node.input[1]]
    zero, = [value for value in model.graph.initializer if value.name == node.input[3]]
    weight = numpy_helper.to_array(weights).astype("i1")
    inner, width = weight.shape
    weight_zero = int(numpy_helper.to_array(zero))
    model.graph.output.extend([
        helper.make_tensor_value_info(node.input[0], TensorProto.UINT8, ["N", "T", inner]),
        helper.make_tensor_value_info(node.input[2], TensorProto.UINT8, []),
        helper.make_tensor_value_info(node.output[0], TensorProto.INT32, ["N", "T", width]),
    ])
    tapped = session(model.SerializeToString())
    x = features(wav)
    quantized, input_zero, integer = tapped.run(
        [node.input[0], node.input[2], node.output[0]],
        {"x": x[None, ...], "x_lens": np.asarray([len(x)], dtype=np.int64)},
    )
    for frames in (8, 16):
        samples = quantized[0, :frames].astype("u1")
        exact = (samples.astype(np.int32) - int(input_zero)) @ (weight.astype(np.int32) - weight_zero)
        provider = integer[0, :frames]
        difference = exact - provider
        # Compare against a saturating adjacent-product path without making it
        # the native arithmetic contract.
        positive = samples.astype(np.int32)
        signed = weight.astype(np.int32)
        pairs = positive[:, ::2, None] * signed[None, ::2, :] + positive[:, 1::2, None] * signed[None, 1::2, :]
        pairwise = np.clip(pairs, -32768, 32767).sum(axis=1)
        pairwise -= int(input_zero) * signed.sum(axis=0) + weight_zero * positive.sum(axis=1)[:, None]
        pairwise += inner * int(input_zero) * weight_zero
        data = struct.pack("<3I2i", frames, inner, width, int(input_zero), weight_zero)
        (directory / f"matmul-{frames}.bin").write_bytes(
            data + samples.tobytes() + weight.tobytes() + exact.astype("<i4").tobytes())
        (directory / f"matmul-{frames}-ort.i32").write_bytes(provider.astype("<i4").tobytes())
        print(f"jvscribe_matmul frames={frames} inner={inner} width={width} "
              f"input_zero={int(input_zero)} weight_zero={weight_zero} "
              f"ort_diff_values={np.count_nonzero(difference)} ort_max_abs={np.abs(difference).max()} "
              f"ort_matches_saturating_pairs={np.array_equal(provider, pairwise)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("piper", "config", "jvscribe", "wav", "directory"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    args.directory.mkdir(exist_ok=True, parents=True)
    export_gather(args.piper, args.config, args.directory)
    export_matmul(args.jvscribe, args.wav, args.directory)


if __name__ == "__main__":
    main()
