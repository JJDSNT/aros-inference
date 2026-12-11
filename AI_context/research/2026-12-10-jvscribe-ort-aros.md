# VO6 JVscribe graph on AROS hosted x86_64

The corrected hosted x86_64 kernel from AROS PR #2659 stabilized
automatic MLAS dispatch. The later VO6 increment integrates the graph
through the library and verifies the independent INT64 control on that
kernel. [Integration and corrected-kernel evidence](2026-12-11-jvscribe-inference-library.md)

The owner accepted the consolidated build, test and documentation increment
at `07cda1d` and authorized the standalone VO6 graph experiment.
The scope is batch PCM replay through a native frontend and native CPU
inference, with CTC comparison against Linux. The experiment uses a
private C API probe and the qualified central hosted x86_64 SDK/image
pair from AROS revision `cf305037adbc34dbe47cc1777f2a560eda58232d`.

## Graph and inputs

The [JVscribe test source lock](../../tests/hosted-fixtures.tsv) records the
exact model, symbols and assets used to recreate the two synthetic PCM
controls. Model and token files are local qualification inputs under the
upstream model card's corpus-inherited terms. The Faber assets are
test-only inputs for the existing Linux reference that generated the
audio. The build itself has no dependency on models or fixtures.

A pinned Linux ORT 1.22.1 wheel converts the model to ORT format with
Basic optimizations applied during conversion (Fixed). The operator/type
manifest from this conversion matches the earlier Linux Runtime-style
candidate's JVscribe-only manifest. The converter produced identical
operator/type coverage with different package hashes on repeated runs.
The test verifies upstream input bytes and the generated manifest,
records the package hash and compares the actual outputs. The CTC tokens
and exact resampled PCM bytes match the earlier study. [Previous Linux graph and native frontend evidence](2026-12-09-jvscribe-native.md)

The static profile uses ORT 1.20.1 Basic minimal and the built-in CPU
execution provider. The probe uses one thread per pool and disables
the CPU memory arena and memory pattern. The [exact manifest](../../ports/onnxruntime/jvscribe.config)
selects 44 standard ONNX operator names, including subgraph
conditionals, quantization, integer matrix multiply,
convolution, broadcasting and shape transforms. Input features and CTC
scores are FP32. Lengths are INT64. ML and contrib operator registrations
remain disabled.

## Acceptance and measurements

`make check-hosted-x86_64-jvscribe-ort` runs the two samples in separate
boots with 512 MiB configured and a 1 MiB command stack. The probe checks
an undersized second output buffer, then records monotonic wall time for
session creation and a successful inference. The AROS CRT's `clock()`
is elapsed time at DOS tick resolution, so the native probe uses
`CLOCK_MONOTONIC`. Fbank and graph
measurements are separate. Guest measurements sample Exec free memory
and largest free block before session creation, while loaded, after
inference and after releasing ORT objects. The samples omit executable
startup allocations and peaks between readings. Linux reports process
RSS and CPU/wall time.

The Linux comparisons use the pinned ONNX model with native features to
isolate graph parity and then Linux features to compare the full PCM
path. Both require the expected shapes, valid CTC length, finite outputs,
identical frame argmax and the same greedy transcript. The second
expected transcript retains the Linux reference's error on the name
AROS. The two synthetic controls leave general accuracy, live capture,
causal streaming, long-file behavior, memory admission, coexistence,
model distribution rights and other AROS architectures open.

## Results

`make check-hosted-x86_64-jvscribe-ort` passed with the central SDK,
reusing the qualified ORT CMake workspace and rebuilding against the
JVscribe manifest. The resulting native executable was 16,660,056 bytes
and the ORT package was 71,252,952 bytes. The two PCM files matched
their historical SHA-256 values, and all four upstream test inputs
were independently acquired and verified in an empty cache.
[Official native and Linux test log](evidence/jvscribe-ort-aros/make-jvscribe.log)

| PCM | Fbank frames | Valid CTC frames | Greedy transcript | Argmax mismatches |
| --- | ---: | ---: | --- | ---: |
| A | 94 | 22 | olá mundo | 0 |
| B | 320 | 78 | a voz do arus pode ser usada por diferentes aplicações | 0 |

| PCM | AROS frontend | AROS setup wall | AROS run wall | AROS free-memory delta with session | Linux run wall on native features | Linux peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| A | 5.1 ms | 2.990 s | 0.110 s | 97,376,384 bytes | 0.100 s | 192,676 KiB |
| B | 10.0 ms | 3.065 s | 0.320 s | 97,237,136 bytes | 0.219 s | 215,692 KiB |

The measured inference followed an untimed graph run in both runtimes.
Fbank max absolute differences were 0.0000420 and 0.0002928. With the
same native features, max absolute CTC score differences were 1.3663
and 1.0060. The CTC decisions matched across all valid frames.
The previous diagnostic link had identical native features and CTC
decisions, with different scores. Linux evaluated the original ONNX and
the diagnostic Fixed ORT package with exact score and length parity.
[Diagnostic log](evidence/jvscribe-ort-aros/diagnostic.log) ·
[Linux packaging control](evidence/jvscribe-ort-aros/packaged-host.log)

Exec reported 1,536,128 and 1,605,760 bytes less free memory after
releasing ORT objects. The largest free block also remained smaller.
The snapshots cannot establish repeat-load memory behavior.

The core, language (320 MiB), dynamic INT64 file and buffer control, and
frontend replay checks passed on the previously staged native binaries.
The INT64 boot requires Xvfb access outside the restricted sandbox on
this bench. [Baseline regressions](evidence/jvscribe-ort-aros/regressions.log)

## Reproducibility failure and component attribution

The official AROS executable, ORT package and sample A feature bytes
were held fixed across two boots. The CTC score arrays differed by up to
2.6717968, and one of 22 frame argmax decisions changed. The initial
successful test therefore establishes native graph execution on the
two samples. Numerical reproducibility of the current port failed.

A control independent of ORT keeps a sentinel live in YMM15 across an
involuntary task switch. A peer task writes a different sentinel and
signals through memory. The original task reads YMM15 before any
function call. Two Linux pthreads pinned to the same logical CPU
preserved all four words. In AROS hosted x86_64, the lower two words
survived and the upper two were lost. CPUID and XCR0 reported the same
AVX availability in both environments. [Control source](evidence/jvscribe-ort-aros/ymm-context.c) ·
[Control output](evidence/jvscribe-ort-aros/ymm-context.log)

The pinned AROS hosted x86_64 kernel saves and restores the
`FPFXSContext` portion of the Linux signal frame during guest task
switches. It does not copy the extended YMM state. MLAS detects AVX
using the host-visible CPUID and XGETBV; those observations do not
describe what the guest scheduler preserves. The state loss occurs in
the AROS hosted task switch, and MLAS automatic dispatch exposes it in
ORT. [Pinned AROS context switch](https://github.com/JJDSNT/AROS/blob/cf305037adbc34dbe47cc1777f2a560eda58232d/arch/all-linux/kernel/cpu_x86_64.h#L199-L219) ·
[Pinned MLAS dispatch](https://github.com/microsoft/onnxruntime/blob/v1.20.1/onnxruntime/core/mlas/lib/platform.cpp)

For a causal check, two diagnostic executables used the same link
inputs except for the MLAS archive. The second archive replaced only
`platform.cpp.obj`, with the x86 AVX dispatch condition held false.
Both executables processed the same ORT file and FP32 features in three
boots. Automatic dispatch yielded three distinct score hashes per
sample. The maximum absolute changes from the first boot were 2.879879
and 2.1673508, with one frame decision changing for each sample. In
sample B this changed the transcript from “arus” to “ars”. With AVX
dispatch suppressed for diagnosis, each sample yielded bit-identical
scores across all three boots and preserved its reference transcript.
This establishes the causal link in the tested environment. The
diagnostic archive was built separately from the port. [A/B inputs and outcomes](evidence/jvscribe-ort-aros/mlas-dispatch-ab.log)

[Kernel design investigation and proposed acceptance criteria](2026-12-11-aros-hosted-xstate-design.md)
