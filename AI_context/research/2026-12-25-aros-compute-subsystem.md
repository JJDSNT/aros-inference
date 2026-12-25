# AROS compute subsystem — research checkpoint, 2026-12-25

Status: intermediate research; partial materialization of previously documented hypotheses, with the infrastructure still under construction. This is a source and external-evidence checkpoint for [ISSUE-0001](../issues/ISSUE-0001.md) and [ISSUE-0004](../issues/ISSUE-0004.md), not an acceptance report, implementation authorization or commitment to a new API.

## 1. Original hypothesis and independent developments

The [2026-12-07 research record](compute-accelerators.md), its [original pinned architecture](https://github.com/JJDSNT/aros-inference/blob/f79958f3e037669b17df4e7a48e7f1c941015522/docs/architecture.md) and [roadmap](https://github.com/JJDSNT/aros-inference/blob/f79958f3e037669b17df4e7a48e7f1c941015522/docs/roadmap.md), and the [2026-12-11 heterogeneous-compute design](https://github.com/JJDSNT/aros-inference/blob/c45da23ee12178ec318cb6a66144959822861b40/docs/heterogeneous-compute.md) establish the earlier hypothesis: reuse native AROS device infrastructure, separate compute from display ownership, accommodate different classes of accelerator and keep device-specific execution mechanisms distinct from inference orchestration.

The owner's architectural references include [Linux ACCEL](https://docs.kernel.org/accel/introduction.html) (device infrastructure and specialized accelerator drivers) and [Windows ML](https://learn.microsoft.com/en-us/windows/ai/new-windows-ml/overview) (model execution through execution providers and heterogeneous hardware). They illuminate different layers, not a requirement to reproduce either system. Vulkan was a practical GPU research candidate, not a required interface for every accelerator. The original scope also includes neural and tensor accelerators, including integrated and external devices.

The owner shared this architectural vision with other AROS developers. Recent independent developments are consistent with parts of it; this record does not establish formal coordination, causality, authorship of their contributions, or adoption of the entire proposed architecture. In particular, the AROS shared Vulkan loader predates the December Inference proposal.

## 2. Source-reviewed developments in AROS

| Date | Upstream evidence | Finding and boundary |
| --- | --- | --- |
| 2026-11-14 | [Kalamatee: shared Vulkan loader](https://github.com/aros-development-team/AROS/commit/b75e6543c682f0763471e71f32281a8f13c0609a) | Shared Vulkan infrastructure already existed before the Inference proposal. |
| 2026-12-22 | [Kalamatee: compute HIDD](https://github.com/aros-development-team/AROS/commit/11fc6b8836c7ef10d9dc214cfb8bc926fea87f72), [interface header](https://github.com/aros-development-team/AROS/blob/11fc6b8836c7ef10d9dc214cfb8bc926fea87f72/workbench/hidds/compute/include/compute.h) | `compute.hidd` introduces a system-level `hw.compute` registry and a generic per-device `hidd.compute` base. Driver registration/enumeration uses the native hardware subsystem; `GetObjectClasses` and `CreateObject` allow device-specific interfaces to be exposed. Compute devices need not conceptually be display devices. This is not yet a generic resource, scheduling, memory or accelerator-capability API. |
| 2026-12-22 | [Kalamatee: NVIDIA per-card registration](https://github.com/aros-development-team/AROS/commit/dfc79a50b8b40d236894e3e9982f585bd2975308); [Vulkan loader integration](https://github.com/aros-development-team/AROS/commit/5a2e83a27dc2bb3cfed974ccde97cafeda1951a6) | The Vulkan loader enumerates registered compute drivers that expose `hidd.vulkan`, independently of its surface/display selection; surface-less instance enumeration can collect physical devices across drivers. The loader includes a conditional software fallback. A shared device registry does not imply pooled memory, common queues or automatic workload distribution. See [loader initialization](https://github.com/aros-development-team/AROS/blob/5a2e83a27dc2bb3cfed974ccde97cafeda1951a6/workbench/libs/vulkan/vulkan_init.c) and [instance implementation](https://github.com/aros-development-team/AROS/blob/5a2e83a27dc2bb3cfed974ccde97cafeda1951a6/workbench/libs/vulkan/vulkan_instance.c). |
| 2026-12-24 | [terminills: AROS PR #2912](https://github.com/aros-development-team/AROS/pull/2912), reviewed head [95d28f5](https://github.com/terminills/AROS/commit/95d28f564f7a17292fc5d7264573195a55ece69a) | Open/unmerged proposal at this checkpoint: Mesa 26.3.0 RADV via on-demand `radv.amdd`, per-card compute registration, bus identification and card-specific state. Author-reported x86-64 SMP surface-less client tests used both AMD RX 9060 XT and NVIDIA RTX 3060. The driver is x86-64 only. No two-AMD-card qualification was reported; in the reported setup, device registration is still tied to creation of display objects and cards without a connected monitor were not offered for compute. Surface-less client operation is not proof of headless boot or display-independent device initialization. Some earlier tests were not rerun after the last multi-card changes. |

This is concrete progress toward a native common registration layer, with Vulkan as one consumer. The reviewed sources do not establish a complete Linux ACCEL equivalent, an NPU/TPU driver, common accelerator identity/capabilities across APIs, global admission control or cross-device execution semantics. No source in this review was built or run by Inference.

## 3. External runtime evidence

The [ONNX Runtime WebGPU case](../../docs/backend-integration.md#4-concrete-case--onnx-runtime-webgpu-on-aros), recorded on December 18, reports two December 17 runs of ORT 1.29.1 with Dawn/Vulkan and SqueezeNet on AROS x86-64. The logs enumerate both AMD RX 9060 XT (RADV) and NVIDIA RTX 3060 (NVK); the selected device differs between runs. Both report 41 WebGPU kernels, matching displayed output prefixes and softmax sum of 1. Profile files are named in the screenshots but were not independently examined. These are external observations, not qualified Inference results. The reported Mesa version is 26.2.7.

The demonstrations predate the December 22 compute HIDD changes. They therefore cannot serve as evidence of integration with the new registry. They also do not establish full numerical equivalence, physical execution independently of the provider report, performance, simultaneous multi-GPU operation or a bare-metal configuration. An unfreed Exec signal (0x10000) is reported in both. PR #2912 includes a compatibility-layer wake-signal cleanup fix; a causal relationship with the ORT signal warning has not been demonstrated. Keep the cleanup question open.

Other independent ecosystem work includes terminills' open [llama.cpp port PR #29](https://github.com/aros-development-team/ports/pull/29) and [stable-diffusion.cpp port PR #30](https://github.com/aros-development-team/ports/pull/30), with author-reported Vulkan GPU runs and CPU profiles. The owner has also shared preliminary observations of CUDA/PyTorch port work. Its exact source revisions, runtime coverage, linkage to the HIDD architecture and maturity have not been established by this review. These are relevant directions, not qualified Inference backends; none demonstrates a common CUDA/Vulkan/NPU execution interface.

## 4. Hypotheses and their current evidence

| Earlier hypothesis | State at this checkpoint | What remains to be established |
| --- | --- | --- |
| Native shared compute-device discovery separate from graphics | Partially materialized in source: `hw.compute`, per-device HIDDs and Vulkan enumeration | Registration without display initialization, stable lifetime, identity and device classes across runtimes/platforms |
| More than one GPU/backend can be exposed | Source support and external GPU demonstrations | Independently reproduced native enumeration and selection on pinned revisions; concurrency, ownership and contention are separate tests |
| Reuse established ML runtimes rather than implement tensor execution in the OS | External ORT WebGPU and other port evidence | Reproducible native build, observed placement, numerical and lifecycle qualification; integration with Inference is pending |
| Extensible infrastructure for non-GPU accelerator classes | Architectural possibility, no qualified physical NPU/TPU path | Drivers, firmware, compiler/runtime interfaces, capabilities and graph execution feasibility for specific devices |
| Runtime-aware selection, fallback and multi-client inference | Existing Inference research/design, not established by the upstream changes | Model/provider compatibility, identity correlation, explicit policy, resource accounting and measured contention/failure behavior |

## 5. Candidate integration boundary for Inference

A natural candidate path to test, not a dependency decision:

```text
Inference model/session/request + policy and telemetry
  -> existing ONNX adapter
  -> ONNX Runtime (execution providers)
       CPU     -> existing CPU path
       WebGPU  -> Dawn -> vulkan.library -> compute HIDD -> GPU
       CUDA    -> compatible CUDA stack, if and when verified
       NPU/TPU -> device-specific provider/runtime, if and when available
```

Dawn belongs to the demonstrated WebGPU route; it is not a universal prerequisite for ONNX, Inference or future accelerators. Whether the exact Dawn build uses the new native loader/registry must be verified. CUDA and future neural or tensor-accelerator providers may require different runtimes, compiler and firmware dependencies. Do not force Vulkan, CUDA or a GPU-kernel abstraction onto graph-oriented accelerators.

- **AROS** owns native device exposure and driver-specific interfaces. Reuse the system registry where appropriate; do not create a competing independent hardware registry or require `compute.hidd` for the CPU path.
- **ONNX Runtime and its providers** own graph partitioning, supported operations, allocation and execution within their runtime contracts. Inference should not duplicate graph partitioning or presume it controls driver queues.
- **Inference** retains the existing model/session/request and tensor contract and can coordinate participating inference engines through qualified provider/device preferences, effective placement, fallback policy and observable resource/lifetime behavior. This is not a system-wide hardware scheduler.

Keep physically present devices, OS-exposed devices, runtime-visible adapters, model-compatible providers and actual execution placement distinct. Multiple APIs may expose the same physical GPU; do not count them as independent capacity or identify hardware across runtimes solely by name or ordinal. Correlate stable identifiers (where available), PCI/topology and provider evidence; retain unknowns and avoid speculative deduplication. Distinguish strict selection from allowed CPU fallback. Preserve ownership, synchronization and quiescence before releasing shared resources even if a request is cancelled. No relaxation of existing dispatch gates or assumption of cross-runtime memory sharing follows from this checkpoint.

## 6. Research continuation within the existing roadmap

The current qualified Inference ONNX profiles remain reduced, statically linked CPU builds on ORT 1.20.1. The external 1.29.1 path is neither installed nor qualified in this project. Use the [existing backend integration and qualification guide](../../docs/backend-integration.md) and [heterogeneous-compute acceptance](../../docs/heterogeneous-compute.md) when authorized, rather than introduce another integration plan or milestone:

- M0/M2/M3 (ISSUE-0001/0004): extend the pinned source audit; obtain exact sources, licenses, SDK/build and runtime dependencies; reproduce Vulkan device discovery, software/physical execution and display-independent initialization separately. Distinguish native hardware, hosted forwarding and software execution.
- M1/M5/M6: retain CPU controls; qualify a standalone matched ORT CPU/WebGPU build and full numerical comparison, profiles of effective placement, repeatability and cleanup before evaluating optional provider configuration in the existing ONNX adapter. Preserve current STT/TTS behavior; model-specific operator/type/shape and performance qualification is still required.
- M8/M10: exercise multi-client contention, device loss, cancellation/quiescence and resource ownership; establish evidence before proposing compatible API/ABI changes.
- M7: investigate specific accelerator driver/provider feasibility independently; no physical NPU/TPU requirement for Inference delivery.

No new implementation, SDK change, runtime test, upstream PR or acceptance decision was made in this checkpoint. The [roadmap](../../docs/roadmap.md), [ADR 0001](../../docs/adr/0001-inference-first.md), [ADR 0002](../../docs/adr/0002-execution-infrastructure-and-modelhub.md), qualified profiles and Express/Voice/J0/J1 priorities remain unchanged. The evidence is incremental and may be refined or contradicted by future pinned source and reproducible tests.
