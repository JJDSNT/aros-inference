# Disposable E1a probes

These sources are for ISSUE-0002 and ISSUE-0005. The conversion is intentionally specific to the SHA-256-pinned Model Zoo MNIST-12 source artifact. The probe library uses its own module name and single test vector. It has no public inference API.

## Convert and compare

Use the ONNX and NumPy versions in the [prior evidence](../e1-2026-12-07/README.md). Run `python convert.py mnist-12.onnx <output-dir>`. The converter folds each channel bias into its convolution, retains the explicit 5×5 padding and floor pooling, and transposes the final matrix to ncnn's output-major order. Verify `mnist.param` SHA-256 `9178420477adba939d43a62d9eed837ae37d32a65bb51f2da19dbefe71e3e687` and `mnist.bin` SHA-256 `7738573de8c35ced18fd9df357400d105203bb00495dcda74417df4772fefc87`. For redistribution, retain the upstream model provenance and notices. This repository stores conversion instructions and numerical logs, without copying weights or test images.

Build `probe.cpp` with `-DPROBE_STANDALONE`, the ncnn source and generated `src` include directories and the previous Linux host archive. Pass the param and weight paths as arguments. Run `python compare.py ../e1-2026-12-07/mnist-reference.log host.log <guest-log>` once both are available. The comparison rejects missing, duplicated and nonfinite logits and applies the prior absolute-plus-relative tolerance to each value. The allocation wrapper records request sizes for the input, blob and workspace allocations routed through it. Its peak excludes model weights, C++ standard-library objects, allocator overhead and any bypassed allocations. Each injectable allocation must fail cleanly with zero outstanding tracked bytes, and a subsequent run must recover.

## Native build and boot

The cross compiler is the prior x86_64 AROS GCC 10.5.0. The bootstrap, kernel, generated headers, genmodule and explicit `libautoinit.a` come from the local `aros-build-mcpmaster-hosted` image, with source checkout `AROS-mcpmaster` at `cf305037adbc34dbe47cc1777f2a560eda58232d`. The version-matched header and archive supply the generated `_set_lib*` entry points. The cross compiler's bundled Developer tree predates those entry points. Bootstrap SHA-256 is `74215e21e65cef85288eb14c7d0bd70329dd4822da8fd0c0ede7a8ebbf98dedc` and kernel SHA-256 is `8243593a68994c575525420ed2e8b246e73d1e0c40f1476e17cf57769eafb9b1`.

For `e1probe.conf`, call genmodule with `-c <conf> -d <generated>` for each of `writefiles`, `writeincludes` and `writelibdefs`, passing `e1probe library` after the command. Precreate the generated directory and its `proto`, `clib`, `inline` and `defines` subdirectories. Compile the generated start and end C files with `-I<generated> -I<image>/Developer/include -include e1probe_libdefs.h`. Compile `module.cpp` as C++11. Link with cross-g++ `-nostartfiles`, the start/module/end objects in that order and the image's `Developer/lib/libautoinit.a` explicitly. Build the independent `client.c` with cross-gcc and the generated include tree. It calls the generated vector via its base and links without module or backend objects.

The ncnn variant compiles `module.cpp` with `-DPROBE_NCNN` and adds `probe.cpp` and the target ncnn archive to the library link. The first full target archive did link into a standalone CLI, but the image loader rejected an `R_X86_64_REX_GOTPCRELX` relocation (42). Set `-Wa,-mrelax-relocations=no` for target ncnn and probe compilation to avoid those relocations. Build CPU FP32 only, with `NCNN_INT8=OFF` and `NCNN_BF16=OFF`; leaving INT8 on while pruning layers made x86 convolution depend on omitted GEMM symbols. Limit enabled layers to Input, Convolution, ReLU, Pooling, Padding, Flatten and InnerProduct, retaining the other prior CPU options.

Use a writable copy of the hosted AROS image. Install `e1probe.library` in `Libs`, the client in `C`, and artifacts in the volume root. The tested image entered the emergency shell when the display driver could not instantiate. Pipe `Execute S:Startup-Sequence\nEndCLI\n` to `boot/linux/AROSBootstrap` from the copied volume root, with a 32 s timeout. In the copied startup sequence set `FailAt 21`, run `C:e1client >SYS:e1-result.log` for the C++ runtime-only case or add `SYS:mnist.param SYS:mnist.bin` for the ncnn variant and end with `C:Shutdown`. The bootstrap log captures constructor/destructor markers separately from the client log. The earlier lifecycle log is valid even though the preceding standalone ncnn command was rejected by the loader.

## Observed results

The final ncnn proof additionally passed `NCNN_DISABLE_PIC=ON` and set `-fno-pic -fno-pie` alongside `-Wa,-mrelax-relocations=no` for ncnn and the C++ probe files. The attempt with relaxation disabled and PIC still enabled emitted GOTPCREL relocations and failed before C++ initialization. The compact build logs include the initial configure command and each relevant reconfiguration. The final link command is in `target-link.log`.

The hosted proof logs are `aros-bootstrap.log` (constructor/destructor) and `aros-ncnn.log` (vector invocation, outputs and assertions). The latter must end in `E1PROBE COMPLETE`. `comparison.log` captures the pass for all 20 logits in each environment. `host-truncated.log` records a separate Linux test with the first 12,000 bytes of the converted weights and a clean nonzero return. `m68k.log` records the target macros, explicit compilation and preprocessing comparison.

Artifact SHA-256 values for the observed build:

- Independent client `b5b2f9a88a488544f2cf951a650bd06f91583f6bb2e2b63c7e9d6fb7c961c4c4`.
- Unstripped ncnn probe library `0d5e1cb54fccce0c046780490daea8479a59cc151312169b86280ba675ad532f`.
- Hosted genmodule `208c3c97a8c635fa7ec153fb8600984dbe6fc924e91fbc38f23f0170ea43a8d3`.
- Hosted libautoinit.a `1e7ddc2d61a4b9f8643247bbbb697018a8520add8323b613d929ff21ad909554`.
