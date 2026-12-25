# Heterogeneous and distributed inference coordination

Status: planned architectural refinement of existing M0–M10; no implementation authorization. Parent: [roadmap](roadmap.md), [ADR 0001](adr/0001-inference-first.md). Inference is the functional delivery target. Supporting compute work remains research/reference architecture/bounded PoCs; production drivers and a general compute subsystem are not committed. Physical NPU coverage is not a release gate. Functional implementation gates below are follow-on inference work informed by M milestones, not retroactive changes to completed profiles.

## Target

Native applications discover usable execution targets and express preferences through inference.library. Engines retain kernel execution, graph partitioning, internal device scheduling, buffer allocation and transfers. The library coordinates participating engines through capability discovery, identity correlation, policy, admission, bounded requests, telemetry and recovery. Do not duplicate ggml scheduling or ORT graph partitioning. No universal graph IR or mandatory compute.library.

Distinguish physical devices, runtime endpoints, model compatibility and actually selected execution targets. Device identity can be unknown; never merge by ordinal or display name. Use verified UUID/PCI/topology evidence where available. Memory budgets are estimates, not reservations; distinguish shared/dedicated heaps and avoid double-counting. Admission controls only participating clients; external applications and drivers can change availability. Report unknown telemetry explicitly.

Policy candidates: explicit CPU/device selection, prefer GPU/NPU, automatic selection, latency/power hints; distinguish strict requirements from preferences. Do not promise cross-engine model interchange, preemption or state migration. Fallback must be compatible, observable and safe: distinguish unsupported operators, initialization failure and runtime failure. Stateful requests and partial outputs cannot be silently replayed. Cancellation does not imply hardware quiescence. Preserve existing lifecycle, ownership and completion rules.

## Local and distributed execution

Location is independent of engine and device class. Represent local hardware, remote model services and engine-managed remote compute endpoints as distinct target kinds; do not pretend an opaque service exposes its physical GPU or NPU. Report actual placement only when evidenced. Support explicit endpoint configuration first; optional mDNS/DNS-SD discovery on trusted LANs is a candidate, not authentication or automatic authorization.

- Remote inference: a remote service executes a model and returns typed results or supported partials. Protocol adapters translate to the native model/session/request lifecycle; keep HTTP/JSON and vendor-specific schemas at adapter boundaries.
- Remote compute: an engine delegates operations to remote resources (ggml RPC is a candidate, subject to pinned-version, transport and security audit). Reuse engine scheduling and transfers; do not expose unauthenticated RPC to untrusted networks.
- Distributed inference: engine-supported partitioning across local and/or remote devices, with explicit compatibility, state and topology constraints. Do not promise arbitrary cross-engine graph partitioning.
- Inference serving: optional E7 server exposes selected AROS capabilities; it is a consumer of the library, not a prerequisite for remote consumption.

Policy candidates include LOCAL_ONLY, REMOTE_ONLY, PREFER_LOCAL and PREFER_REMOTE, orthogonal to device preferences. No implicit remote fallback or disclosure of model inputs, biometric data or credentials. Require explicit endpoint trust and data-egress authorization; biometric login remains local/offline by default. Evaluate TLS or authenticated protected transport, credential handling, endpoint identity, model/version compatibility, privacy, latency, bandwidth, quotas and cost ceilings where supported. Discovery metadata is untrusted. Do not claim remote memory reservation or physical placement from opaque service metadata.

Bound connections, requests, streaming buffers and deadlines. Distinguish cancellation requested, acknowledged and confirmed remote completion; a disconnect does not prove remote work stopped. Report unknown effects and avoid automatic replay of stateful, partially delivered or billable requests without an explicit safe retry contract. Keep local operation available without networking. Validate reconnect, timeout, authentication failure, malformed responses, backpressure and remote resource exhaustion. No mandatory network stack dependency for CPU-only profiles.

### Distributed acceptance extension

M0 inventories remote protocols and pinned engine capabilities; M3 models endpoint identity and trust separately from physical devices; M4 evaluates virtual/remote compute transports without conflating them; M5 qualifies remote runtime adapters and engine-native RPC/distribution; M6 exposes location preferences and effective target information; M8 covers network admission, quotas, latency, cancellation and uncertain effects; M10 qualifies integrated local/remote execution. ISSUE-0012 owns the focused remote feasibility evidence; E7 owns optional serving and service discovery. Preserve all original milestone obligations.

Demonstrate a native client using a local model and a compatible remote service on a separate machine, with explicit selection, bounded streaming where supported, output/reference checks, measured latency and network faults. Separately qualify engine-managed remote compute and mixed local/remote partitioning where supported, proving actual execution placement. A mock validates contracts but is not remote hardware evidence. Test that local-only policy never sends inputs over the network. Qualify optional E7 serving with an independent client; do not make it a prerequisite for remote inference. Record protocol versions, trust assumptions, platform limits and unsupported features.

For engine/EP intake, native standalone controls, integration and matched overhead evidence, use the [backend integration and qualification guide](backend-integration.md). Its ONNX Runtime WebGPU case is an external demonstration pending source intake and reproduction, not an accepted GPU profile or new execution priority.

## Traceability and acceptance

| M | Supporting milestone evidence | Functional inference outcome / follow-on gate |
|---|---|---|
| M0 | Pinned source, license, capability and dependency inventory | Distinguish upstream, compiled, available and qualified capabilities |
| M1 | CPU numerical fixtures and measured baseline | Reference outputs and latency/memory comparisons |
| M2 | Headless Vulkan compute PoC: enumerate, dispatch, synchronize, read back; software then physical where feasible | Qualify actual accelerated model execution via M5; software is not physical acceleration |
| M3 | Device/ownership architecture and bounded PoC | Unified target registry, identity and capability queries; test unknown and duplicate identities |
| M4 | Virtual accelerator protocol and fault PoC | Optional adapter with explicit transport, lifetime, reset and failure evidence |
| M5 | Runtime integration and pinned backend capability probes | Enable engine-native acceleration; compare CPU outputs and report actual placement |
| M6 | Experimental native interface and lifetime review | Applications select targets/preferences and query effective placement without engine-specific API |
| M7 | Physical NPU feasibility and bounded PoC where hardware exists | Optional qualified NPU adapter; no universal coverage or release dependency |
| M8 | Resource, fairness, cancellation and reset experiments | Cross-engine cooperative admission, accounting, priorities, concurrency and recovery; contention/fault fixtures |
| M9 | Optional agent consumer contract | Demonstrate native consumer without making agents a dependency |
| M10 | Review evidence and ABI compatibility | Integrated qualification, regression and explicit limitations; no stable ABI before gates |

## Integrated demonstration

A native client enumerates qualified targets, selects strict CPU and accelerator preferences, runs representative models on two distinct engines, reports effective placement and compares against CPU references. Where physical acceleration is available, prove actual device execution, not just successful API calls. Exercise shared-device contention, bounded admission, cancellation, allocation failure, device loss and recovery; verify no leaks or premature completion. Record latency, throughput, memory, fairness, fallback and platform-specific limits. A software/mock run validates contracts but does not satisfy physical acceleration evidence. NPU and virtual targets qualify separately. Do not claim full heterogeneous delivery until the applicable functional gates pass.

Sequence by dependencies rather than M numbering: CPU registry/policy fixtures; Vulkan software reference; physical compute proof; engine adapters; concurrent shared-device qualification; optional virtual/NPU targets; ABI review. Preserve voice priority and existing deferrals. No code or build changes in this planning update.

## Upstream materialization checkpoint (2026-12-25)

The [research checkpoint](../AI_context/research/2026-12-25-aros-compute-subsystem.md) records partial source-level materialization of earlier compute-discovery hypotheses in AROS, external runtime demonstrations, and remaining gaps. The native compute registry and Vulkan integration are relevant foundations, not a qualified Inference backend or a system-wide scheduling contract. The existing acceptance criteria, baseline, roadmap and priorities remain unchanged.

## Pinned baseline and research gaps

[Source manifest](../ports/sources.tsv): ncnn 20250503, llama.cpp a7a98e0fffed794396b3fbad4dcdbbc184963645, GCC 10.5.0, AROS SDK source cf305037adbc34dbe47cc1777f2a560eda58232d. [ORT manifest](../ports/onnxruntime/sources.tsv): 1.20.1. Current qualified profiles are CPU; do not assume newer upstream APIs exist in these pins. OpenCV is planned under CV, not a current port.

Audit pinned ggml device registry/scheduler, ncnn Vulkan device/allocator APIs, ORT provider configuration and available operators, and future OpenCV backend/target controls. Compare OpenVINO AUTO and IREE HAL as references, not mandatory ports. Audit AROS loader, Mesa/driver support, PCI/HIDD ownership, compute queues, SPIR-V, synchronization and memory mapping under ISSUE-0001/0004. No functional native Vulkan compute path has been established by this review. Hosted host-side acceleration must be labeled separately from native hardware support.

References: [Vulkan memory budget](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_memory_budget.html), [Vulkan device identity](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceIDProperties.html), [ORT design](https://onnxruntime.ai/docs/reference/high-level-design.html), [ggml pinned source](https://github.com/ggml-org/llama.cpp/tree/a7a98e0fffed794396b3fbad4dcdbbc184963645/ggml), [ncnn pinned source](https://github.com/Tencent/ncnn/tree/20250503), [prior compute research](../AI_context/research/compute-accelerators.md). Exact API and build audits remain pending.
