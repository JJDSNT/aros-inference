# Build and validate E1 on hosted x86_64 AROS

The build produces a disk-loadable library, an independent C CLI, and staged SDK headers. The runtime is ncnn 20250503 in reduced CPU FP32 mode. The CLI and library communicate through the genmodule interface. The CLI has no link-time dependency on the runtime.

## Inputs

- The [ncnn 20250503 source archive](https://codeload.github.com/Tencent/ncnn/tar.gz/refs/tags/20250503) with SHA-256 `3afea4cf092ce97d06305b72c6affbcfb3530f536ae8e81a4f22007d82b729e9`.
- The tested x86_64-aros GCC 10.5.0 cross compiler and hosted AROS build root, the directory containing `AROS`, `tools/genmodule` and `Ports/host/gcc/gcc-10.5.0`. The image was built from JJDSNT/AROS `cf305037adbc34dbe47cc1777f2a560eda58232d`. Tool and image fingerprints are recorded in the [probe evidence](../AI_context/research/evidence/e1-probe/README.md).
- The original ONNX Model Zoo MNIST-12 file, trained with CNTK. The [offline converter](../AI_context/research/evidence/e1-probe/convert.py) checks SHA-256 and writes the FP32 model blocks. Use the [recorded host dependencies](../AI_context/research/evidence/e1-probe/README.md) to run it. E1 consumes only `mnist.bin`. Its expected digest is `7738573de8c35ced18fd9df357400d105203bb00495dcda74417df4772fefc87`. [Model provenance and upstream license](https://github.com/onnx/models/tree/main/validated/vision/classification/mnist)

```sh
scripts/build-e1.sh /path/ncnn-20250503.tar.gz /path/x86_64-aros /path/bin/linux-x86_64 /tmp/e1-build
python3 AI_context/research/evidence/e1-probe/convert.py mnist-12.onnx /tmp/e1-model
python3 scripts/verify-e1.py /path/bin/linux-x86_64/AROS /tmp/e1-build/stage \
  /tmp/e1-model/mnist.bin /tmp/e1-logs --cycles 3
```

To install manually, copy the stage's `Libs/inference.library` and `C/inferencetest` to the corresponding AROS directories, and merge `Developer/include` into the experimental SDK include tree. Invoke `inferencetest path:mnist.bin` to run both fixtures. The optional `--verify` exercises input checks, repeated execution and native lifecycle in two tasks. The verifier boots a scratch copy of the image, stops early on a detected guest crash, enforces a wall-clock timeout and compares the complete logits. On the tested hosted image it reaches DOS through the fallback console when the display driver cannot initialize.

For allocation fault injection use `INFERENCE_TEST_ALLOCATIONS=1` on the build command and point the verifier at `stage-test`. The private test option is available only in that build. It covers staged model and session rollback, an actual C++ exception inside the library, and failures at all nine tracked request allocator calls. The normal build rejects the private test option with other unknown options.

## Linking and loading

The image's genmodule, Developer headers and explicit `libautoinit.a` provide the matching `_set_lib*` helpers. Compile the runtime and adapter with `-fno-pic -fno-pie -Wa,-mrelax-relocations=no` and ncnn with `NCNN_DISABLE_PIC=ON`. The audited guest loader rejects GOTPCRELX and does not implement the residual GOTPCREL relocation produced with relaxation disabled and PIC enabled. Keep the reduced layer set and FP32-only configuration together. The enabled x86 convolution references INT8 GEMM when INT8 is enabled, even for this FP32 graph.

The installed cross compiler's libgcc unwinder aborts on this target because it leaves the DWARF register size table uninitialized without a machine fallback unwinder. The hosted AROS GCC source tree already contains the correction. The build compiles its checked `unwind-dw2.c` as a module-local replacement object and leaves the installed SDK and AROS source tree intact. Override the location with `GCC_SOURCE` if the matching tree is stored elsewhere. The library registers `__eh_frame_start` in its own libgcc runtime at init and deregisters at expunge. At expunge an exit hook also frees the statically linked libstdc++ emergency exception pool. Without that hook, the empty open/expunge control retained 75,776 guest bytes per cycle. Backend entry is serialized. C++ exceptions are handled within the library's own frames and do not cross the vectors.

## Artifact and ownership constraints

Format `INF_FORMAT_MNIST12_FP32` represents the embedded E1 topology with three consecutive blocks of little-endian FP32 weights and biases. Each has a zero storage tag. The library requires exactly 23,988 bytes, snapshots the input before decoding and checks every tag and weight encoding. Weight magnitude must be below 256. Graph parameters are compiled into the library. The external artifact supplies numerical parameters only.

The input is normalized FP32 NCHW `[1,1,28,28]` in `[0,1]`. Output is FP32 NC `[1,10]` with raw logits. Clients own the aligned buffers and keep them valid through the call. Handles belong to their creating Exec task. A session retains a model if the client releases its model handle early. Release all handles before the last open reference closes. Calls on a released handle are outside the contract. The library serializes ncnn calls across all clients for the E1 backend configuration.

This configuration covers the MNIST topology and experimental SDK version 1. ONNX parsing, arbitrary ncnn graphs, adaptive execution and target support beyond the tested image remain separate work.

## Distribution

The project code is MIT. The tested ncnn build uses BSD-3-Clause code and the zlib-licensed `sse_mathfun.h`. Preserve both notices from the [ncnn license file](https://github.com/Tencent/ncnn/blob/20250503/LICENSE.txt). The reference weights follow the Model Zoo provenance above. The offline Python converter has host dependencies only. Include the applicable AROS SDK notices and the exact GCC runtime source, license and Runtime Library Exception obligations for binary distribution. The build includes compiled portions of GCC's libgcc/libstdc++ and the AROS SDK archives. This repository distributes the build instructions and project source, without prebuilt archives, AROS images or third-party weights. CPU inference has no accelerator firmware requirement.

The E1 and E2 native clients select the boot image Developer directory
as their compiler sysroot, including startup objects. Rebuild and restage
the clients when changing the image SDK.
[Hosted startup investigation](e5-failure-investigation.md#nested-ncnnsnn-trap)
