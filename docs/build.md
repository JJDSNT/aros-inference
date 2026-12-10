# Build inference.library

Use GNU Make and Python 3.11 or later on a Linux build host, with a C
compiler, CMake, Ninja, curl, GNU tar, patch and sha256sum. Install the
qualified hosted x86_64 application toolchain and SDK as a pair. The
default is `~/aros-sdk/hosted-x86_64/current`. Set `AROS_SDK` to the
pair's installation directory to select another qualified installation.
[Toolchain policy](https://github.com/JJDSNT/aros-matter/blob/main/docs/toolchain-policy.md)

| Target | Contents | Stage |
|---|---|---|
| `make hosted-x86_64-core` | ncnn and native SNN | `.inference-build/hosted-x86_64/core` |
| `make hosted-x86_64-language` | Core plus static llama.cpp and its standalone control | `.inference-build/hosted-x86_64/language` |

Run the target from the checkout root. Make verifies the selected
compiler, linker, SDK and runtime fingerprints. It downloads the locked
source archives, applies the port patches, builds the matching host
genmodule and produces `Libs/inference.library`, independent clients in
`C/` and SDK headers in `Developer/include/` under the stage.
[Pinned sources and notices](../ports/sources.tsv)

`BUILD_JOBS` sets the native compilation parallelism. An unchanged
build reuses the port archives and staged outputs. Changing project
sources rebuilds the stage while retaining compatible port artifacts.
The stage link updates after all outputs have been produced.
`INFERENCE_TEST_ALLOCATIONS=1` and `INFERENCE_TRACE_REQUESTS=1` select
separate instrumentation stages with `-alloc` and `-trace` suffixes.

`make clean` removes generated sources, intermediates and stages while
retaining the verified downloads. `make distclean` removes the download
cache as well. The Makefile lists the qualified targets with `make help`.

Run verification on a writable copy of the paired guest. Model fixtures
are test inputs supplied separately from the build. Use
[E1](build-e1.md) for MNIST and [E2](build-e2.md) for nested ncnn/SNN.
The integrated language profile of the central pair was qualified at
320 MiB. Its 256 MiB integrated compatibility remains pending.
[Language controls](../tests/e4/README.md) · [Port evidence](../AI_context/issues/ISSUE-0024.md)

[Clean clone and native regression results](../AI_context/research/evidence/unified-build/hosted-x86_64.txt)
