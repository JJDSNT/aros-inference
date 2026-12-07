# E1a evidence, 2026-12-07

## Source inputs

GitHub codeload tarballs by tag. SHA-256 values identify the bytes used for source inspection.

| Repository | Tag | SHA-256 |
|---|---|---|
| Tencent/ncnn | 20250503 | `3afea4cf092ce97d06305b72c6affbcfb3530f536ae8e81a4f22007d82b729e9` |
| ggml-org/ggml | v0.9.4 | `24bd1500aef27147b92d023cff6dcffdfc8da9c56750f941f5d5d1b53875c623` |
| ggml-org/llama.cpp | b6000 | `9be103102d597a9820a525158f91d349ba84e19e12a9177bd591b67c82d2fc0f` |
| leejet/stable-diffusion.cpp | master-802-e92e86f | `4aea7e5a8a283da0ad6cc7086857d36313a69cafb1b48d42e487ae87c6b0fbcd` |
| iree-org/iree | v3.4.0 | `5636f6a9cfc19d3f39d2b97452a13d9cf9660cf5d54707fa8b99ba7ea2f4cf65` |
| microsoft/onnxruntime | v1.22.0 | `12761fe106f59825e2904f521cb2cefb0129a41f02d6b96f358faea244fdbab1` |
| openvinotoolkit/openvino | 2025.2.0 | `15cd5c9beb320a8feadd18bcae40970608de154d5057277281dc53dd7023e383` |

Tarballs do not include populated submodules. The stable-diffusion.cpp ggml gitlink and its feature compatibility with llama.cpp require a separate revision comparison. AROS source inspection used the local JJDSNT/AROS checkout at `d58e6f83119a3c03d62282e164c60a61c7812d6c`. The specific Exec, TagItem and genmodule lifecycle source files cited in the report also match local upstream/master `cf305037adbc34dbe47cc1777f2a560eda58232d`.

## Probes

- **Linux x86_64 ncnn archive.** Hypothesis: configuration without Vulkan, threading, OpenMP or optional CPU dispatch builds. Pass criterion: produce the static archive. CMake 3.28.3, GCC 13.3.0, Release. Set `NCNN_OPENMP`, `NCNN_THREADS`, `NCNN_VULKAN`, `NCNN_RUNTIME_CPU`, `NCNN_AVX`, `NCNN_AVX2`, `NCNN_AVX512`, `NCNN_FMA`, `NCNN_BUILD_TOOLS`, `NCNN_BUILD_EXAMPLES`, `NCNN_BUILD_BENCHMARK`, `NCNN_BUILD_TESTS` and `NCNN_PIXEL` to OFF. Run `cmake --build <build> -j 6`. Passed. Archive was 3,990,722 bytes with the default layer set and baseline x86 SIMD. This is a host archive size. See the configuration and compressed raw build logs.
- **AROS SDK CLI.** Hypothesis: the SDK can compile C++11 with its standard library and AROS headers, then link a CLI. Passed for x86_64 GCC 10.5.0 and m68k GCC 6.5.0. Compile the snippet below with the corresponding cross-g++ using `-std=c++11 -c probe.cpp -o probe.o`, then link with `probe.o -o probe.cli`. Compiler executable SHA-256 was `caf28272ea99811421016175f311a6477dbba24c9888547b7908b32a96e59479` for x86_64 and `de547f3b767e93100bb9d47516d2d33c6786f29a71c9ebd23e11ed2fb4e7b7eb` for m68k. Local paths are in the cross-configuration log. These hashes identify the compiler binaries, with complete SDK and guest image provenance still to be recorded before a guest run. Target macros identified little-endian with 8-byte pointers and big-endian with 4-byte pointers respectively. The m68k compiler defined `__BYTE_ORDER__` as `__ORDER_BIG_ENDIAN__` but did not define `__BIG_ENDIAN__`. This probe does not execute the CLI or establish constructor behavior in an Exec library.
- **AROS ncnn objects.** Hypothesis: selected loader and scalar layer translation units compile with both SDKs. Pass criterion: the `net`, `modelbin` and generic `innerproduct` objects build. The cross log contains the configure commands and the initial wrong object targets. CMake's Generic platform uses `.obj`; invoke `make -C <build> -f src/CMakeFiles/ncnn.dir/build.make -j2` with `src/CMakeFiles/ncnn.dir/net.cpp.obj`, `src/CMakeFiles/ncnn.dir/modelbin.cpp.obj` and `src/CMakeFiles/ncnn.dir/layer/innerproduct.cpp.obj`. x86_64 passed. Unmodified m68k failed because upstream selected x86 flags. The same object check passed with a temporary source copy and the generic branch below. Weight decoding still requires an endian fix or explicit compiler setting and numerical validation. No upstream or project runtime code was changed.

```cpp
#include <vector>
#include <cstdio>
#include <exec/libraries.h>
#include <utility/tagitem.h>

static_assert(sizeof(((TagItem*)0)->ti_Data) == sizeof(void*), "tag width");
struct Probe
{
    std::vector<int> data;
    Probe() : data(1, 42) {}
};
static Probe probe;
int main() { return std::printf("%d\n", probe.data[0]) < 0; }
```

Insert before the MIPS branch in the temporary ncnn CMakeLists.txt. Preserve the other cross settings, with only the irrelevant x86 feature flags omitted in the generic run.

```cmake
elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "m68k")
    set(NCNN_TARGET_ARCH generic)
```

## Model reference

Pass criterion: ONNX checker accepts the original model and independent CPU inference produces both 10-element float output vectors. Passed on Linux. The log preserves input digests, graph, metadata and complete outputs, with a host GPU enumeration warning from ONNX Runtime despite explicitly selecting CPU. No classification accuracy claim follows from these synthetic fixtures.

Reproduce with the original Model Zoo MNIST-12 blob matching the logged digest, CPython 3.11.15, ONNX 1.19.1, ONNX Runtime 1.23.2 and NumPy 2.2.6. Use `onnx.checker.check_model`. Create an ORT session with `CPUExecutionProvider`, one intra-op thread, and `ORT_DISABLE_ALL` graph optimization. Bind `Input3` with shape `[1,1,28,28]` and row-major FP32. Use all zeros and a ramp with element `(i % 17) / 16` in flat index order. Input hashes use little-endian FP32 bytes. Read all ten logits from `Plus214_Output_0`. The proposed starting comparison is `abs(actual - reference) <= 1e-5 + 1e-4 * abs(reference)` for every finite output. Review this tolerance before target runs based on host conversion parity and operation ordering.
