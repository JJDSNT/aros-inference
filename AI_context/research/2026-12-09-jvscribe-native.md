# JVscribe native frontend and typed graph boundary

The full native inference gate remains open. This increment has two
executed components: feature extraction in AROS hosted x86_64, and
full graph evaluation on Linux using those native features. Neither
the synchronous inference.library entry points nor IFG1 changed.
The backend contention work stays separate.

## Executed parity and resource controls

The pinned 16 kHz S16 mono samples were made from two existing
Portuguese WAV fixtures with FFmpeg. The same PCM bytes fed native
Kaldi-native-fbank and the Python reference. The AROS probe uses
kaldi-native-fbank 1.22.3 (Apache-2.0) and its pinned KissFFT
febd4caeed32e33ad8b2e0bb5ea77542c40f18ec (BSD-3-Clause).

| PCM sample | Native features | Native feature wall time | Guest free-memory delta with features retained | Host graph CPU | Host peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| jv-known-a | 94 × 80 | 5.0 ms | 832,080 bytes | 69 ms | 251,836 KiB |
| jv-known-b | 320 × 80 | 10.0 ms | 958,464 bytes | 187 ms | 252,116 KiB |

Guest memory is an AvailMem difference around the client with input
and features resident, without peak tracking. Host RSS includes model
load, a failed capacity probe and a successful run in one process.
Disabling the host CPU arena and memory pattern lowered RSS to
205,464 / 206,684 KiB with identical outputs and CPU times of
90 / 233 ms. This confirms sensitivity to allocator policy and
does not establish a 256 MiB native budget.

The native and host feature differences peaked at 0.000042 and
0.000293. With identical native features and the same ORT package,
the C binding output matched Python ORT bit-for-bit. Feature differences
and ONNX-to-ORT packaging can separately change scores. Neither changed
any frame argmax in these two examples. The valid output lengths were
22 and 78 frames. Greedy CTC reproduced “olá mundo” and “a voz do arus
pode ser usada por diferentes aplicações”. The second transcript retains
the reference transcription error. This is parity on two samples,
without a broader accuracy claim. Audio and model files stay local.

## Operator and backend decision

The pinned JVscribe ONNX has 10,662 nodes and 44 operator kinds including
subgraphs. The host CPU execution provider ran the entire graph,
including dynamic quantization, integer matmul, broadcasted shape
operations, conditionals and temporal convolution. The original
operator inventory and the derived JVscribe-only ORT kernel/type
manifest are attached. The latter comes from the specific ORT package.
A reduced runtime has not yet been built from it. The previous
native MatMulInteger probe remains the only trained inference
operator exercised natively for this candidate.

The private C binding experiment uses named FP32 and INT64 tensors and
checks rank, dimensions, overflow and caller byte capacity. It reads
actual output dimensions and validates all target buffers before copying
any results. Both utterances exercised rejection of a short second output
without changing the first output or its descriptor. The length tensor
is independent of the score tensor and the application performs CTC.
The included probe is deliberately bounded and experimental. It does not
define public tensor tags, an ORT backend ID or an inference.library ABI.

The C binding compiles with the matched AROS SDK. Its native link
requires OrtGetApiBase from a native ORT build. The SDK cannot compile
the standard ORT POSIX environment includes for mmap, syscall, ftw
and dynamic loading. The pinned ORT source also calls thread-affinity
and host file mapping APIs. A reduced build must provide a port of
that platform layer and qualify its CPU execution path and allocator
behavior. Linking the Linux binary would exercise a host runtime.
The existing fixed FP32 ncnn graph path lacks the typed multi-input,
multi-output and operator coverage required here. Extending that loader
for this model alone would not address those generic gaps.

Model rights remain open for distribution as documented in STT research.
The test uses the pinned model locally and records its digest.
[Evidence](evidence/jvscribe-native/) ·
[ORT custom build](https://onnxruntime.ai/docs/build/custom.html)
