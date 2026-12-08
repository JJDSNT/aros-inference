# Current state — 2026-12-07

ISSUE-0014 is closed following owner approval. E1 is complete on hosted x86_64 AROS. [Implementation report](research/2026-12-07-e1-implementation.md) · [Build and verify](../docs/build-e1.md)

E1 uses the approved ncnn 20250503 reduced CPU FP32 backend and SDK version 1. The independent inferencetest CLI executes a converted trained MNIST-12 CNN through the disk-loaded inference.library. All 20 logits matched the independent reference in three production cycles and in the fault-instrumented run. Tests cover malformed artifacts and bindings, retained models, separate-task clients, shared-model session isolation, expunge and allocation recovery. The native build uses matching AROS lifecycle tooling and a module-local unwinder from the image's GCC source tree. Expunge releases the module's libstdc++ emergency exception pool.

The API/ABI remains experimental. Prior m68k compile and endian-path evidence is preserved, with runtime validation outside E1. Compute remains research. Agent integration stays optional.

Stateless, stateful and adaptive execution are part of the [architecture](../docs/architecture.md). E1 implements stateless inference. [ISSUE-0015](issues/ISSUE-0015.md) records Pestinha as a candidate for post-E1 SNN research, including sparse implementation, custom ncnn operators, temporal state, learning isolation, persistence, licensing and neuromorphic Compute references.

The [separate AROS C++ runtime audit](research/2026-12-07-aros-cxx-runtime.md) records upstream provenance and local adaptations. The [post-E1 priorities](../docs/post-e1-priorities.md) preserve the earlier sequencing proposal.

ISSUE-0015 is closed following approval of the [Pestinha reference and backend design](research/2026-12-07-pestinha-snn.md). The original and both forks have identical neural source and reference outputs for the tested schedule. E2 [ISSUE-0018](issues/ISSUE-0018.md) is closed. The private C engine passes autonomous replay on the host. The experimental interface proposal was approved and integrated. The separate [m68k probe](research/evidence/m68k-0015/README.md) passed disk loading and big-endian decoding for a disposable C library. ncnn logged no logits in the bounded emulator attempts. [ISSUE-0016](issues/ISSUE-0016.md) and [ISSUE-0017](issues/ISSUE-0017.md) record independent upstream contribution candidates pending authorization.

E2 v2 is integrated and validated on hosted x86_64. Independent clients exercised both backends, including the ncnn client running while SNN sessions remained live. E1 logits matched prior reference values. [ISSUE-0018](issues/ISSUE-0018.md) was approved and closed. The native SNN memory readings could not resolve suballocations. This limitation does not block E2 closure. See the [native acceptance report](research/2026-12-07-e2-native.md) and [persistent reproduction instructions](../docs/build-e2.md). Local build outputs and acquired artifacts belong in ignored `.e2-work/` and can be regenerated using pinned inputs and versioned scripts.

[E3 ISSUE-0019](issues/ISSUE-0019.md) is open for implementation following approval of the [experimental contract](../docs/e3-async-proposal.md). The [hosted Exec preflight](research/2026-12-07-e3-async-research.md) passed its message, cancellation signal and child-reap sequence. The private C scheduler now has host coverage for admission, FIFO, cancellation arbitration and receipt retention. Next, integrate common backend dispatch, the Exec worker and event transport, and validate disk-library lifetime. Work artifacts belong in ignored `.e3-work/`.

The [E3 common-dispatch probe](research/evidence/e3-dispatch-probe/README.md)
cross-built and passed standalone E1 logits, then the nested ncnn invocation
during SNN coexistence faulted in Exec_43_RemHead. The runner stopped. The
probe patch and logs are archived for diagnosis. The shipped E2 path remains
active. Preserve the first failure and isolate nested client lifecycle before
reintroducing the dispatch change. E3 workers, public vectors and joined
shutdown remain pending.
