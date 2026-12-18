# Architecture — working hypotheses

Separate model execution (model preparation, tensor operators, sessions and runtime selection) from general compute (discovery, capabilities, contexts, memory, queues, completion and recovery). Remote inference is a runtime backend, not a local hardware driver.

Target AROS library: inference.library for model services (E1 experimental delivery). Candidate lower-layer mappings: compute.library for generic compute if needed; compute.device for asynchronous Exec I/O if justified; HIDD/OOP for hardware abstraction; resource only for shared arbitration or registry if required. None is an accepted ABI. Vulkan may already provide much of the GPU compute path; do not introduce a competing driver or duplicate ownership of hardware.

## Scope and maturity
Inference is the functional production target. Compute is a reference architecture and bounded PoC, not a stable API or production subsystem. See [ADR 0001](adr/0001-inference-first.md). Limits derive from backend constraints or from the artifact and the running system, not from the qualified scope; see [ADR 0002](adr/0002-execution-infrastructure-and-modelhub.md). Prefer direct existing runtime/backend integration where appropriate; a generic compute layer is not mandatory on the inference execution path.

## E1 inference boundary
Use opaque model/session/request lifetimes, discoverable model formats and backend capabilities, typed tensor metadata and explicit ownership. Delegate model parsing and execution to backend. Do not freeze an operator catalog or require universal graph IR. Start with synchronous CPU inference; consider async semantics before extending the interface. Keep generative token streaming and sampling optional. See [first delivery](first-delivery.md) and the [pinned source audit and experimental ownership contract](../AI_context/research/2026-12-07-e1-source-audit.md). Session retains Model, and Request can remain internal for synchronous E1. Specify Tensor shape, type, layout, byte count and ownership independent of the backend representation.

The [E1 experimental contract](experimental-contract.md) records the ownership and failure semantics proposed after the native loader and model probes.

Prefer C for new native components, including an eventual sparse SNN/LIF backend. Keep C++ in third-party runtime integrations and use Python/NumPy for independent experimental reference results.

## Preserve out-of-core execution as an architectural option

Owner direction (2026-12-17): current Inference design and Express decisions must not unnecessarily preclude future execution of models larger than physical RAM, including selective MoE expert streaming and layer/tensor streaming. This is a present compatibility constraint, not authorization to implement or qualify those modes now. Apply it to new or changed Model/Session/Request, resource admission, backend, loader and service contracts; keep the existing resident-mode implementation and acceptance evidence.

- Keep model identity, logical model/tensor size, storage location and actual resident working-set size conceptually distinct. Admission must remain backend/profile-specific; do not turn the current E4 full-weight memory check, contiguous allocation requirement, or load mode into a universal public invariant. Resident-only backends may continue to apply their existing conservative checks.
- A loaded Model means a validated usable backend handle, not a public guarantee that all weights are resident or addressable through a single permanent CPU pointer. Keep internal tensor storage, residency, cache and scheduling decisions opaque to clients. Explicit tensor buffers supplied by an application retain their own access and ownership contracts.
- Preserve backend control of format parsing, lazy/positional artifact reads and internal allocation; do not require every backend or server to copy entire artifacts into RAM. Use checked, sufficiently wide artifact sizes and offsets independently of native pointer width; retain endian independence. No particular paging API, cache algorithm, artifact layout or new abstraction is mandated.
- Preserve artifact availability and stable identity for as long as the backend may read it, including retained sessions, requests and asynchronous I/O until quiescence. Optional Passarela-managed leases must be held accordingly by the owning consumer; direct MODELS: loading remains independent. Do not mandate that Passarela or a server intermediates backend reads.
- Maintain capability-aware resource estimates and admission, bounded work, cancellation and failure semantics without assuming that all I/O occurs at initial model load. Do not claim out-of-core support before qualification. Keep weight access distinct from streamed partial results.
- At reviews of current contracts (including Express/J0/J1 and any proposed ABI stabilization), check affected changes against these invariants. If a design would prevent a future non-resident backend, document the conflict and prefer a compatible alternative, or bring the trade-off to the owner before freezing it. No speculative ABI fields, generic paging subsystem, mandatory refactor or new delivery gate is required solely by this direction.

See [deferred out-of-core research and references](roadmap.md#deferred-research--out-of-core-inference-and-moe-expert-streaming). Implementation choices and scheduling remain open; existing roadmap priorities and qualified profiles are unchanged.

## Execution modes

- **Stateless inference** evaluates a request against a prepared model. Examples include classification, recognition and conventional feed-forward networks. This is the E1 mode.
- **Stateful inference** allows a session to retain recurrent, temporal or iterative state across requests. Examples include recurrent networks, LLM KV caches and iterative generation.
- **Adaptive neural execution** allows a supporting backend to update neural state and learning parameters during execution. Examples include spiking networks, synaptic plasticity and online learning. Model retains the immutable topology, initialization and artifact identity. Session owns mutable potentials, temporal/recurrent state, adaptable weights, random state and workspace. Persistence and reset semantics belong to the supporting backend and must preserve session isolation.

Pestinha is a candidate reference application for the adaptive mode. Its reported Brain/LIFBrain boundary connects sensory stimulation, time advancement, motor output and persistence. The [post-E1 reference traces](../AI_context/research/2026-12-07-pestinha-snn.md) support a sparse C backend independent of ncnn. Custom ncnn operators remain a comparison point, and neuromorphic architectures remain Compute references. Adaptive execution is an optional backend capability. E1 introduces no ABI elements for it. See [ISSUE-0015](../AI_context/issues/ISSUE-0015.md).

## Training, adaptation and personalization (deferred)

Distinguish generic inference, reference-based personalization/enrollment (which may not change weights), offline training/fine-tuning, and existing backend-specific adaptive learning. Preserve the option to integrate compatible trained models, adapters and explicitly owned conditioning or learning state without requiring a trainer in inference.library. Keep base artifacts immutable, user/session state isolated and model compatibility explicit. Training location, engine, job interfaces, packaging and native feasibility remain open. See [model training, adaptation and personalization](model-training.md) for shared constraints, W7/TB5 voice cases, artifact lifecycle and deferred research. Existing execution modes, adaptive SNN evidence and delivery priorities are unchanged.

## E3 asynchronous execution

The approved [E3 experimental contract](e3-experimental.md) implements shared dispatch, per-session FIFO, bounded workers and copied async buffers, with Exec notifications and a single terminal event after quiescence. Module references protect workers through final cleanup. Ordinary client opens remain application-owned, and forced task removal in critical regions is unsupported. Kernels currently share a library execution gate. Backend parallelism remains a future capability subject to runtime and ownership validation.

## Integrated voice

The [formal native voice module boundary](voice-architecture.md#formalized-native-voice-module) is an owner direction for KITTY Express. Voice is a logically independent capability module, currently housed with the existing Inference implementation. Generic neural execution remains inference.library-owned; native/conventional audio providers and optional neural adapters are voice-owned. Agents and KITTY need no embedded duplicate voice or LLM runtime. No separate library or frozen ABI is required.

The [voice architecture](voice-architecture.md) composes native, conventional and neural capabilities through explicit selection. Neural adapters use inference.library Model, Session and Request; audio ownership, DSP and application profiles sit above them. Native agents cooperation is optional. The [VO0–VO13 roadmap](voice-roadmap.md) governs implementation and preserves separate TTS tracks and evidence-based packaging.

## Visual capability boundary (candidate, deferred)

Record the functional modularity hypothesis discussed 2026-12-18: evaluate a logically independent Visual capability module, analogous to Voice but not necessarily sharing its internal or physical packaging. Visual is a candidate umbrella for three separable concerns:

- Vision: interpretation of still images and frames (classification, detection, segmentation, OCR, recognition and related model-specific pre/postprocessing).
- Graphics/image generation and transformation: generative images, restoration, enhancement, super-resolution and intermediate previews; not a replacement for the AROS graphics system, renderer or general GPU compute stack.
- Video: understanding, tracking, synthesis/interpolation and temporal processing over ordered frames; stream clocks, buffering, continuity, dropping/backpressure and per-stream state are explicit.

Investigate sharing only genuinely common visual infrastructure: image/frame descriptors, pixel formats and color information, dimensions/stride/planes, timestamps and ownership, format conversion, bounded buffers and optional device-resident surfaces. Preserve typed Model/Session/Request as the generic neural execution contract; Visual adapters may compose classical operations and optional neural execution without making OpenCV, camera capture, codecs, graphics drivers or accelerators mandatory inference-core dependencies. Capture, decoding/encoding, display and rendering should reuse existing native providers with explicit lifetime and completion boundaries; no assumption that all frames must be copied to CPU RAM. Preserve backend ownership, out-of-core compatibility, endianness independence, and eventual safe concurrency across voice, visual and language paths.

Visual capabilities should be independently consumable by native applications, with Agents and workflow components as optional consumers/orchestrators, not prerequisites. Keep application presentation, biometric enrollment/authentication policy, and general-purpose audiovisual workflow execution outside the generic inference core. For audiovisual streams, coordinate timestamps and lifetime across Voice and Visual without mandating a global media subsystem.

This is a research/design option, not a decision to create a new library, repository, daemon, ABI, universal frame IR, or three physical modules. Evaluate commonality and independent consumer needs through the existing [Computer Vision architecture](computer-vision-architecture.md), [CV roadmap](computer-vision-roadmap.md), E6 image/video modalities and optional E7g/E7h workflows; reuse their evidence and milestones rather than duplicating scope. Voice Express remains the active delivery; no visual implementation or change in priorities is authorized by this entry.

## Contracts to investigate
- Capability negotiation: operator graphs versus programmable kernels, formats, precision, memory domains, queue limits and optional features.
- Ownership: explicit context, buffer and job lifetimes; alignment, DMA mapping, cache coherence, address width, overflow and quotas.
- Asynchronous completion: signals/message ports, fences, deadlines, cancellation versus actual device quiescence; never free in-flight buffers prematurely.
- Multi-client scheduling: fairness, backpressure, graphics coexistence, reset scope and fault containment.
- Device discovery and removal: integrated SoC, PCIe, USB and virtual devices; distinguish device loss from job failure.
- Security: AROS shared address space does not imply Linux-style process isolation. Establish actual DMA/IOMMU and trust boundaries; do not claim isolation without evidence.
- Portability: x86/ARM/m68k, endian and pointer width, optional acceleration, CPU fallback only when semantically valid.

## Decision gates
Audit AROS source at a pinned revision; demonstrate CPU inference and investigate Vulkan compute; compare graph-oriented and virtual accelerator designs using bounded PoCs where feasible. Document ownership and failure semantics before stabilizing inference interfaces. Do not gate inference delivery on production compute or physical NPU support. Keep third-party licensing and firmware constraints explicit. No code imported at initialization.

## Multimodal and generative evolution
Distinguish tensor execution, optional generative requests and multi-model pipelines. Do not assume token-only outputs or single-step execution. Diffusion requires model-specific scheduling, latent state and optional progress/cancellation; keep these extensible and separate from OS scheduling. See [generative research](../AI_context/research/2026-12-07-generative-inference.md). E1 remains synchronous CPU inference.

The [E4 proposal](e4-language-proposal.md) maps language Model and Session state to the same Request lifetime. Bounded, typed partial results preserve space for future image, audio and video adapters.

## Optional inference services (E7)

A standalone server (working name `inferenceserver`) may expose selected inference capabilities through HTTP adapters for OpenAI-compatible, Ollama-compatible and optionally Anthropic Messages-compatible APIs. Native applications continue to use Exec library vectors directly. HTTP, JSON, protocol-specific chat schemas and streaming framing remain outside inference.library. The server is a consumer of Model, Session, Request and typed partial/terminal events, not another inference engine. Remote inference as a backend remains a separate concern.

Translate network disconnects and cancellation into native request lifecycle operations; preserve quiescence, bounded buffering, event acknowledgement and terminal completion. Define explicit model/session ownership, context limits, admission quotas, authentication and transport security before non-loopback exposure. Optional DNS-SD discovery must reflect actual transport and access policy. Do not imply tool execution, agent orchestration, model downloads or full vendor API parity. Unsupported capabilities must be reported explicitly. Pin protocol versions and validate supported subsets with independent clients. E7 is optional and requires separate implementation approval; it creates no dependency on aros-agents or aros-mcp.

## Optional audiovisual workflows (E7g/E7h)

Introduce a separate optional workflow executor above inference.library only when justified by E6 evidence. Native clients may use it independently of HTTP; simple inference requests bypass it. A ComfyUI-compatible adapter may translate a pinned subset of API prompt graphs into typed, validated operations. Distinguish executable API graphs from editor workflow serialization. Investigate submission, queue/status, progress via WebSocket, interruption and output artifact retrieval against the upstream contract before claiming compatibility.

Validate graph dependencies, cycles, node capabilities, typed ports, shape/format compatibility, bounded intermediate artifacts, resource admission, cancellation propagation and quiescence of all active requests. Preserve deterministic seeds and model identity where supported. Reject unknown nodes and arbitrary executable custom-node code; constrain file paths and uploads, and never expose unrestricted filesystem or command execution. Keep workflow scheduling distinct from backend diffusion scheduling and native Request scheduling. No new core ABI or mandatory graph IR is implied.

References for future audit: [ComfyUI](https://github.com/Comfy-Org/ComfyUI) and [server documentation](https://docs.comfy.org/); [GStreamer](https://gstreamer.freedesktop.org/) and [FFmpeg](https://ffmpeg.org/) for conventional media processing; [OpenTimelineIO](https://opentimelineio.readthedocs.io/) for editorial interchange; [OpenFX](https://openeffects.org/) for effects plugins. These are complementary references, not selected dependencies. Cine Toaster and other native media applications are potential consumers, not prerequisites. Start with an independently validated minimal graph and supported-node manifest; defer full UI, arbitrary custom nodes and general media editing. Implementation requires separate approval.

### Responsibility boundary: inference, workflows and agents

Neural operator graphs belong to the model/backend execution layer. Application workflow graphs coordinate typed operations and artifacts across inference requests and conventional media processing; they do not require an agent. Agentic graphs coordinate goals, planning, decisions, delegation and tool use, and may invoke workflows or inference directly. A workflow can be launched by a conventional application, an HTTP adapter or an agent. MCP may expose workflow capabilities as tools but is not a mandatory execution dependency.

E7g incubates a logically independent reusable workflow component; E7h is a protocol adapter consuming it. Neither belongs inside inference.library or requires aros-agents. A server-local experimental implementation is acceptable if the boundary remains explicit. Packaging as a separate library or project is a later evidence-based decision, not an approved deliverable. Keep agent policy and autonomy outside the workflow executor; explicit branching and iteration alone do not make a workflow agentic.

## Heterogeneous inference coordination (planned)

See [heterogeneous compute architecture and acceptance matrix](heterogeneous-compute.md). The library coordinates device capabilities, policy, admission, request lifetime and recovery across participating engines; it delegates internal graph scheduling, kernels and allocation to those engines. This is an inference-layer goal, not a commitment to a general compute subsystem. Existing CPU profiles remain valid. Implementation and ABI changes require separate approval.

### Distributed execution (planned)

Treat location as independent of engine/device class. Remote model services are runtime endpoints, not local hardware drivers; engine-native RPC and distributed scheduling remain delegated to the engine. Use explicit trust, egress and location policies, bounded transport adapters and observable cancellation/failure semantics. No implicit remote fallback. E7 serving remains a separate optional consumer layer. See [distributed execution and acceptance](heterogeneous-compute.md#local-and-distributed-execution) and [ISSUE-0012](../AI_context/issues/ISSUE-0012.md).

## Optional ModelHub integration

[AROS ModelHub](https://github.com/JJDSNT/aros-modelhub) owns model acquisition, catalog, immutable artifacts and installed-version lifecycle. inference.library retains parsing, compatibility validation, loading, execution and placement policies. Optional adapters may resolve installed packages and query compatibility with explicit evidence; direct loading remains supported without ModelHub. Remote catalog availability is not execution authorization. The library is the source of descriptive metadata, resource estimates, admission conditions and execution statistics; ModelHub may consolidate them and keep history. [ADR 0002](adr/0002-execution-infrastructure-and-modelhub.md) This is planned integration only and does not change active voice work or existing milestone priorities.

## Shared model namespace (accepted 2026-12-14)
MODELS: is the shared default assign, including multiassigns and explicit user paths. Conventional model files and directories remain freely organized and directly loadable. Each physical MODELS: root may contain an isolated managed OCI Image Layout under a reserved child directory (provisional name Passarela/), with ModelPack packages and complementary SQLite catalogs. Passarela can discover and catalog conventional models in place without assuming ownership, copying or conversion. Inference does not open those catalogs or require OCI, ModelPack or SQLite; applications may load native paths/bytes directly or obtain resolved paths/components and a lease from Passarela. Conventional discovery must exclude identified managed subtrees and internal blobs; optional application-level aggregation distinguishes conventional, externally cataloged and managed identities without duplicate entries. Remote references do not require local weights. No PASSARELA: compatibility fallback is required. This does not change active Inference priorities or freeze an ABI.

