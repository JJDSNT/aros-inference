# ISSUE-0024 — Reproducibility backlog for earlier external ports

Status: reproducibility verified on hosted x86_64. Integrated E4 was requalified at 320 MiB with the central pair. The earlier integrated 256 MiB profile remains a separate compatibility checkpoint. [Port requirement](../../docs/aros-port-reproducibility.md)

| Earlier component | Versioned baseline | Follow-up |
|---|---|---|
| ncnn, E1 and later consumers | The build script, verified release archive reference, reduced configuration and SDK assumptions are documented. | Add scripted acquisition and a clean-checkout run of the qualified build. Check provenance of the SDK/GCC inputs and the local runtime unwind object built from matching AROS GCC sources. [E1 recipe](../../docs/build-e1.md) |
| llama.cpp, E4 | Build scripts and the static AROS patch are tracked. | Audit archive acquisition, SDK and compiler-runtime inputs, and notice collection as one clean replay procedure. [E4 recipe](../../tests/e4/README.md) |
| WebRTC AEC3 and VAD | The AEC3 script verifies two archives supplied by the caller and applies tracked WebRTC and Abseil patches. VAD lists the required compilation units. | Add scripted acquisition and verify the complete AEC3/VAD recipes from an empty work directory, including dependency notice locations. [Voice benches](../../tests/voice/README.md) |
| SpeexDSP, fixed and floating point | Both configurations and the upstream archive hash are documented. | Add a tracked fetch and build entry point for both variants. Audit the exact native build flags and license/notice locations against the qualified artifacts. [Voice benches](../../tests/voice/README.md) |

Regularize these components in their own increments with fresh acquisition, build and smoke evidence. ONNX Runtime is tracked separately under ISSUE-0022 and serves as the first recipe under the new requirement.

## Native dependency inventory

The hosted application toolchain is GCC 10.5.0 with GNU Binutils 2.32 and
collect-aros from AROS `79f9976d5b1ae5303d9dc292329456253b0acae1`. The paired
Developer and image are from `cf305037adbc34dbe47cc1777f2a560eda58232d`.
Use the central compiler wrappers and their Developer directory. The
SDK static link includes AROS CRT and library stubs, libgcc and libstdc++;
the language profile also uses pthread. The E1 module generator is the
host tool from the same image build, with SHA-256
`208c3c97a8c635fa7ec153fb8600984dbe6fc924e91fbc38f23f0170ea43a8d3`
for the tested binary. [Central toolchain evidence](https://github.com/JJDSNT/aros-matter/blob/5d2fa60/AI_context/evidence/sdk-maintenance/hosted-central-recheck.txt)

| Component | Consumer | Native configuration |
|---|---|---|
| ncnn 20250503 | E1, E2/E3 ncnn and IFG1 | Reduced static CPU FP32, fixed layer list, baseline x86_64, without PIC, OpenMP, threads, Vulkan or quantized kernels. No source patch. |
| llama.cpp b6500 and bundled ggml | Optional E4 backend | Static CPU, one qualified architecture variant, with the AROS static patch for portability and serialized validation. |
| GNU GCC 10.5.0 | Module-local unwind object | The four consumed GCC source files match the locked pristine GNU source. Keep their existing checks and the module-local lifecycle. |
| SpeexDSP 1.2.1 | VO8 replay executables | Independent static fixed and floating point builds. No source patch. |
| WebRTC APM 1.3 and Abseil 20220623.1 | VO8 AEC3 and standalone VAD probes | Static C++17, target-only pkg-config lookup, WebRTC and Abseil AROS patches. VAD is extracted by the linker from the same WebRTC archive. |

The portable SNN engine, IFG1 container, asynchronous worker and PCM
front ends are project code. The native AHI/speech probes call AROS SDK
services. Flite, Piper, Python ONNX, TFLite and model preparation are
host reference dependencies, separate from the native link. The ORT
prototype has its own manifest and remains a standalone control.
The existing m68k and AArch64 evidence retains its original limits.

[Source, integrity and notice manifest](../../ports/sources.tsv) ·
[Verified acquisition](../../ports/acquire.py) ·
[Checked source preparation](../../ports/prepare.py) ·
[SpeexDSP build component](../../ports/build-speexdsp.py)

The build components are inputs to the future unified build. Retire
redundant entry points after equivalence and clean-clone construction have
passed. [Consolidation order](../../docs/roadmap.md#next-delivery)

The reusable interfaces are `acquire.py CACHE ID...` and
`prepare.py CACHE {gcc,llama,speexdsp} DESTINATION`. Pass the prepared GCC
directory as `GCC_SOURCE` to the existing E1 builder and supply the
central `AROS_DEVELOPER` and matching `AROS_GENMODULE`. Pass the prepared
llama.cpp tree to the existing E4 builder. The AEC3 builder takes the
locked Abseil and WebRTC archive files. `build-speexdsp.py CACHE PAIR WORK`
produces both archives and their native replay executables.

## Hosted validation

All six source archives were downloaded again from their locked URLs.
The acquisition helper also rejected a corrupt cached archive. The
pristine GCC archive supplies the exact unwind inputs, including the
headers that the module-local compilation needs. The E1 script accepts an
explicit central Developer path and the matching host genmodule. The
existing llama.cpp and WebRTC adapters retain their build entry points.
The source preparation helper applies the pinned llama.cpp patch.
SpeexDSP uses the generated configuration headers from each out-of-tree
build and retains the earlier stack-usage flags.

On hosted x86_64, MNIST, nested SNN, async ncnn/SNN and both KWS replay
controls passed. The standalone llama.cpp control at 256 MiB headless
matched 16 tokens and 32 sampled logits exactly. At 256 MiB with Xvfb,
its second context could not allocate a 41.96 MiB block. The integrated
E4 test failed after the first session at 256 MiB headless and completed
at 320 MiB headless. The 256 MiB integrated run reported a CRT exit
alert. The available run does not establish the precise trigger for that
alert. The central pair therefore has a 320 MiB tested integrated E4
profile. The earlier 256 MiB evidence belongs to the earlier pairing.

SpeexDSP fixed, SpeexDSP floating point and WebRTC AEC3 reproduced their
previous PCM byte for byte and passed gap/reset controls. WebRTC VAD
preserved the onset/end frames and recovered after the injected gap.
The VAD output includes the current sample-position and event counters.
The results apply to replay and do not extend audio route qualification.

[Executed controls and artifact hashes](../research/evidence/ports-0024/hosted-central.txt)
