# Experimental fixed FP32 graphs

`INF_FORMAT_NCNN_FIXED_FP32` (4) is an explicit secondary format of
`INF_BACKEND_NCNN_CPU`. Use `InfLoadModel`, then query tensor metadata and
use the existing Session and synchronous or asynchronous evaluate requests.
Existing vectors and default backend enumeration are unchanged. A build
without this format returns `INF_UNSUPPORTED` when asked to load it. The
format and its limits are experimental.

## IFG1 binary layout

The stream starts with four ASCII bytes `IFG1`, followed by four little-endian
32-bit words for input width, height, channels and layer count. Input is one
FP32 NCHW image with batch size one. The body is a serial chain of one to 32
layers. Each layer starts with 11 little-endian unsigned 32-bit words.
Weights and biases for that layer immediately follow its record.

| Opcode | Arguments after opcode | Parameters |
|---|---|---|
| 1 | output channels, kernel width/height, stride width/height, left/right/top/bottom pad, groups | FP32 OIHW weights with input channels per group, then one FP32 bias per output channel |
| 2 | zero, kernel width/height, stride width/height, five zeros | Unpadded average pooling |
| 3 | ten zeros | Flatten the planar tensor in its native order |
| 4 | output features, nine zeros | FP32 output-major matrix, then one bias per output feature |
| 5 | ten zeros | ReLU |
| 6 | ten zeros | Softmax on a flat vector |

Tensor shapes are derived at load time. Spatial operations require spatial
input, and the dense and softmax layers require a flat vector. Output uses
NCHW or NC as appropriate. There are no external weight references. The
format rejects unrecognized operations explicitly and rejects trailing data,
truncation, zero or oversized shapes, and invalid group/padding parameters.
An accepted graph has weights and biases of magnitude below 256. Requests
accept finite FP32 inputs in [-256, 256], carry bounded capacity and publish
only finite results after execution.

The initial caps are 1 MiB encoded size, 256 spatial axis size, 128 channels,
16,384 values per tensor, 8,388,608 estimated dense/convolution/pooling
operations per request and the existing 128 KiB evaluation allocator.
These are format admission and execution bounds. A specifically shaped
in-budget graph may exhaust the execution allocator and return
`INF_NO_MEMORY`. The synchronous loader and evaluator check for at least
32 KiB available stack before entering ncnn. The hosted client was exercised
on a shell with 128 KiB of stack and the existing async worker stack.

The kernel derives layer names and ncnn parameters from the validated
records. Model identity, audio transforms, keyword labels and decision limits
belong to the consumer. The first converter recognizes a constrained TFLite
subset and dequantizes learned constants at build time. Its calculations are
FP32 and are compared against the original INT8 model separately. Later
formats can support more operators, graph edges, tensor types and bindings
without assigning speech semantics to the runtime.

[Initial native evidence](../AI_context/research/2026-12-09-voice-fixed-graph.md)
