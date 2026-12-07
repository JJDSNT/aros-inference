# Current state — 2026-12-07

ISSUE-0014 is closed following owner approval. E1 is complete on hosted x86_64 AROS. [Implementation report](research/2026-12-07-e1-implementation.md) · [Build and verify](../docs/build-e1.md)

E1 uses the approved ncnn 20250503 reduced CPU FP32 backend and SDK version 1. The independent inferencetest CLI executes a converted trained MNIST-12 CNN through the disk-loaded inference.library. All 20 logits matched the independent reference in three production cycles and in the fault-instrumented run. Tests cover malformed artifacts and bindings, retained models, separate-task clients, shared-model session isolation, expunge and allocation recovery. The native build uses matching AROS lifecycle tooling and a module-local unwinder from the image's GCC source tree. Expunge releases the module's libstdc++ emergency exception pool.

The API/ABI remains experimental. Prior m68k compile and endian-path evidence is preserved, with runtime validation outside E1. Compute remains research. Agent integration stays optional.

Stateless, stateful and adaptive execution are part of the [architecture](../docs/architecture.md). E1 implements stateless inference. [ISSUE-0015](issues/ISSUE-0015.md) records Pestinha as a candidate for post-E1 SNN research, including sparse implementation, custom ncnn operators, temporal state, learning isolation, persistence, licensing and neuromorphic Compute references.

The [separate AROS C++ runtime audit](research/2026-12-07-aros-cxx-runtime.md) records upstream provenance and local adaptations. The [post-E1 priorities](../docs/post-e1-priorities.md) await owner review before new implementation.
