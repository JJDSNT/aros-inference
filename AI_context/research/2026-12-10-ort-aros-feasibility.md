# ONNX Runtime CPU-only feasibility on AROS hosted x86_64

ISSUE-0022 · VO6/S2 · 2026-12-10

A reduced ONNX Runtime 1.20.1 configuration can reach platform compilation on the matched AROS SDK. The native link and graph are still open. The SDK also needs investigation of C++ shutdown and exception handling before a native runtime can be qualified. Keep ORT as an independent backend candidate alongside ncnn. This experiment adds a graph fixture, private test programs and local port evidence. The inference.library ABI and runtime code are unchanged.

## Setup and controls

- Guest and Developer SDK from AROS source `cf305037ad`, x86_64 hosted, cross GCC 10.5.0. The Linux build used GCC 13.3.0 and CMake 3.28.3. The CMake toolchain selects `Generic` locally with processor `x86_64`, the matching sysroot, static try-compiles and `-Wa,-mrelax-relocations=no` for C and C++.
- Sources were extracted outside tracked files. ORT v1.20.1 archive SHA-256 `d4c005506a2bbf88a838b14f8d1578406b8be2fb64abb50beeff908fb272529e`. ORT v1.22.1 archive SHA-256 `9eacbf624d6f7466da81d9beb4399cb8683808b15c1276b7cd56c6907bf59f77`. Eigen from commit `e7248b26a1ed53fa030c5c459f7ea095dfd276ac`, mirror archive SHA-256 `f9dd558b4e0c4b8cafdec90b902c1722d40cf6230a77d53c947af1cfa27d1afa`. Abseil 20240722.0, FlatBuffers 23.5.26, ONNX 1.16.1 and protobuf 21.12 from ORT's pinned dependency list. ORT is MIT. Any redistribution of a compiled runtime requires the corresponding third-party notices.
- The control graph contains only opset 13 `ai.onnx::Add`, with a symbolic length and signed INT64 values outside the INT32 range. The existing bounded binding loads from memory, reuses one session across lengths 1 and 5, and checks exact output values, type, shape and byte count. Session options request one thread for intra-op and inter-op.
- Full Linux ORT 1.22.1 C API results below use process peak RSS, including loader and client. Setup and run times are process CPU for a single invocation. The two runs share the 21,091,568-byte runtime and 16,608-byte client.

| Full host control | Model bytes | Setup CPU ms | CPU ms for two runs | Peak RSS KiB |
|---|---:|---:|---:|---:|
| ONNX | 113 | 22.713 | 0.066 | 22,780 |
| ORT Fixed | 1,296 | 24.479 | 0.075 | 22,488 |

The full host 1.20.1 Python wheel also passed both graph formats. It transcribed the pinned native JVscribe feature replay as **olá mundo** with 22 valid frames, using both the ONNX graph and the previously generated ORT Runtime-optimized package. The prior JVscribe typed operator manifest remains separate from the single-operator control. Use its complete type manifest for a later reduced JVscribe build. [JVscribe evidence](2026-12-09-jvscribe-native.md)

## Linux size reduction

Both ORT 1.20.1 builds passed the same 1,296-byte Fixed package through the C API with exact INT64 results. The checked Basic minimal build rejected direct ONNX with the expected format error. Results are single-process controls with a 16,608-byte client and the same session options in each run.

| ORT 1.20.1 on Linux | Runtime library bytes | Process peak RSS KiB | Setup CPU ms | CPU ms for two runs |
|---|---:|---:|---:|---:|
| Full release wheel | 16,559,416 | 20,296 | 28.339 | 0.079 |
| CPU-only Basic minimal, MinSizeRel, Add manifest | 1,444,216 | 5,276 | 1.094 | 0.082 |

The minimal library is about 91% smaller than the full wheel library, with about 74% lower process peak RSS on this control. The binaries use different release build configurations. These figures apply to the single-operator Linux experiment. JVscribe's larger registry, real sequence lengths and native allocator can change both size and memory.

## Cross-build findings

| Layer | Executed result |
|---|---|
| ORT 1.22.1 | CMake requires GCC 11.1 or newer. The available SDK failed that check. Separately, the host Basic configuration of that release lacked `onnx_minimal.cmake`. |
| ORT 1.20.1 | Reached dependency configuration. The SDK failed the CMake Iconv requirement. No Iconv call was found in the ORT core source. Skipping that link prerequisite in the local cross configuration allowed configuration to finish. |
| AROS code generation | Global CMake PIC passed `-fPIC` and triggered duplicate `__PIC__` definitions under `-Werror`. The experimental static build leaves the toolchain defaults in place. |
| ORT logging and stack traces | Replaced the Linux logging thread ID with Exec `GetETaskID(FindTask(nullptr))` and used `getpid()`. Moved the POSIX stacktrace header under the existing release guard. Both objects compiled. |
| Abseil ELF debug inspection | The general ELF check assumed `link.h`. An AROS exclusion uses the dependency's existing configuration for systems without the ELF loader interface. The two affected objects compiled and the debug archive was produced. |
| ORT POSIX `Env` | Compilation stops at missing `dlfcn.h`. Source review also found mappings, directory walking and path semantics, affinity and thread-pool integration. These services still need a supported native implementation or a verified exclusion from the chosen configuration. |
| Hosted AROS controls | `open/fstat/lseek/read`, `posix_memalign` at 64-byte alignment and `clock_gettime(CLOCK_MONOTONIC)` passed in the guest. The 4,496-byte C probe and 4,304-byte bounded binding cross-compiled as relocatable objects. Native ORT binary size, runtime memory and execution time remain unmeasured. |
| Hosted C++ lifecycle | The probe linked with `-lpthread`. The file and allocator control passed in each diagnostic boot. The C++ thread mode reached notification and join, then hit a hardware bus fault at PC zero before clean exit. A follow-up with a marker after destruction also failed to reach that marker. The independent exception mode reached the 12-second boot timeout with no catch marker. The location and cause of the teardown fault and the exception timeout remain unresolved. |

The experimental patches are scoped to the local source trees. The CMake `Generic` conditions are an experiment for the pinned SDK and would need an explicit AROS toolchain marker before reuse in a maintained port. The next gate is a native platform layer with a static CPU provider, real file, timing and allocation services, and audited error paths for optional services such as provider loading or file mapping. Isolate the SDK C++ teardown fault and exception timeout independently of ORT. The pinned thread-pool source returns no worker pool when the requested size is one. The surrounding runtime can still use C++ synchronization, object destruction and exception handling. Validate link and cleanup with the control graph, then repeat and measure guest memory before introducing JVscribe. Physical and other hosted architectures are outside this checkpoint. [Build and execution evidence](evidence/ort-aros-feasibility/)

Basic minimal consumes offline-optimized ORT packages. For the JVscribe Runtime-optimized package, evaluate Extended minimal or regenerate a Fixed package and compare its output. If direct ONNX loading is required, measure a build with operator reduction and the ONNX parser retained. Keep exceptions enabled for the first linked runtime so failures can propagate through the existing C API. Operator and type reduction narrows the kernel registry. Platform services, serialization/version compatibility and dependency maintenance still need ownership. [ORT custom-build options](https://onnxruntime.ai/docs/build/custom.html)

## Reproduction

Generate the exact control with `python tests/voice/ort_port_fixture.py <work>/fixture` using the full ORT 1.22.1 wheel and Python ONNX. Use ORT 1.20.1 `tools/ci_build/build.py` with `--config MinSizeRel --cmake_generator Ninja --minimal_build --disable_ml_ops --disable_contrib_ops --include_ops_by_config <manifest> --enable_reduced_operator_type_support --skip_tests --skip_submodule_sync`. Configure and build on the host with `--build_shared_lib --update --build`. Provide host protoc 21.12 through `ONNX_CUSTOM_PROTOC_EXECUTABLE` to avoid building the generator locally. Keep the libraries compiled for the target. If using the pinned Eigen mirror, pass `onnxruntime_USE_PREINSTALLED_EIGEN=ON` and `eigen_SOURCE_PATH=<extracted-tree>` through `--cmake_extra_defines`.

For the cross experiment, apply the ORT evidence patch to a local copy and configure with `--update` and `CMAKE_TOOLCHAIN_FILE=<aros-toolchain>`. Apply the separate Abseil patch to the fetched Abseil source. Request `onnxruntime_common` to reproduce the platform checkpoint. For the host C probe, compile `tests/voice/ort_port_probe.c` and `tests/voice/ort_bound_run.c` against the runtime's matching C header, link with `-lonnxruntime` and set the loader search path to the matching runtime. Run one process per graph with `/usr/bin/time -f 'max_rss_kib=%M'`. The native platform control is `tests/voice/ort_platform_probe.c` built with `-D_POSIX_C_SOURCE=200112L` and the matched SDK. Run it in the guest with the ONNX or ORT fixture as its sole argument. Build `tests/voice/ort_platform_cpp_probe.cpp` with the matching cross C++ compiler in C++17 mode, `-lpthread` and the same sysroot and assembler flag. Run the `threads` and `exceptions` modes in separate bounded boots with `Stack 65536`. A progress marker requires a clean guest exit for a pass.
