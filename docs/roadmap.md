# Roadmap

E1 through E5 are complete within their documented profiles. Later milestones remain proposals unless marked complete. Inference is the delivery track; compute milestones are supporting research/PoCs and may proceed in parallel. See [ADR 0001](adr/0001-inference-first.md).

## First delivery and sequencing

[E1 — inference.library](first-delivery.md) is the first functional release objective (ISSUE-0014). Prioritize ISSUE-0002 and ISSUE-0005, including the M1 host reference and a throwaway native loader/CRT check from M6. Then complete the minimal runtime/native portions of M5/M6 and the lifecycle and failure cases from M8 needed for E1. M2–M4 are parallel compute research, not E1 prerequisites. Existing M identifiers are retained; numbering does not imply execution order.

| Milestone | Goal |
|---|---|
| M0 | Source audit, references, licensing and architectural alternatives |
| M1 | CPU reference and numerical fixtures |
| M2 | Vulkan compute proof on software and physical GPU where available |
| M3 | Compute reference architecture and bounded PoC |
| M4 | Virtual accelerator PoC and fault injection |
| M5 | Existing inference runtime integration |
| M6 | Experimental native inference interface |
| M7 | Optional physical NPU backend feasibility/PoC |
| M8 | Multi-client execution, robustness and resource management |
| M9 | Optional aros-agents integration |
| M10 | Inference API/ABI review after evidence |

## Compute milestones — integrated outcome

The M milestones collectively inform and build toward native heterogeneous and distributed inference coordination: applications discover usable devices, express execution preferences, and submit work through inference.library while specialized engines retain kernel execution, graph partitioning and internal scheduling. See [heterogeneous compute architecture and acceptance matrix](heterogeneous-compute.md), including local and remote targets, engine-native distributed execution and optional E7 serving. [ISSUE-0012](../AI_context/issues/ISSUE-0012.md) retains focused remote feasibility research.

Distinguish supporting compute research/PoCs (ADR 0001) from functional inference-library implementation and qualification. Research closure is not delivery acceptance. The matrix defines the intended integrated outcome and follow-on implementation gates; it does not reopen accepted E1–E5 profiles, authorize a production compute subsystem, require all physical accelerators for release, or activate implementation. Current voice priority and other deferrals remain unchanged.

## Research backlog

| ID | Topic | Initial deliverable |
|---|---|---|
| 0001 | AROS GPU/GPGPU and Vulkan | Pinned source audit, compute capabilities, build/run feasibility |
| 0002 | Runtime and tensor backends | ncnn, ggml, IREE, ONNX Runtime, OpenVINO, PJRT comparison and licensing |
| 0003 | Virtual accelerators | NVDLA and virtio-accel feasibility, maintenance and protocol status |
| 0004 | Native compute architecture | Exec, HIDD/OOP, device/resource/library alternatives |
| 0005 | Inference architecture | Model/session/operator contract and backend boundaries |
| 0006 | Agent integration | Optional consumer contract, no dependency on agents |
| 0007 | ARM SoC accelerators | CIX and Rockchip driver/firmware/runtime survey |
| 0008 | x86 NPUs | AMD XDNA and Intel IVPU/Level Zero survey |
| 0009 | External accelerators | Hailo PCIe and Coral USB discovery/lifetime |
| 0010 | Linux accelerator subsystem | DRM reuse, context and scheduling comparison |
| 0011 | Memory and DMA | Ownership, coherence, IOMMU, mapping and limits |
| 0012 | Remote inference and compute | Runtime endpoints, engine-native remote execution, transport, trust and failure semantics |
| 0013 | Scheduling | Multi-client fairness, cancellation and reset semantics |
| 0014 | E1 implementation | Experimental inference.library, CPU backend, CLI and AROS acceptance evidence |
| 0015 | Pestinha and adaptive execution | Pinned SNN references and a proposal for a second CPU backend in C |
| 0016 | AROS C++ exception regression | Independent upstream contribution candidate for loaded-module unwind behavior |
| 0017 | AROS libstdc++ exception pool | Independent upstream contribution candidate for opt-in expunge cleanup |
| 0018 | E2 Stateful and Adaptive Neural Execution | Independent native C SNN/LIF backend and multi-backend hosted validation, complete |
| 0019 | E3 Asynchronous Execution | Experimental request contract, bounded scheduling and native completion, complete |
| 0020 | E4 Language Models | Hosted static CPU language backend and bounded partials, complete |
| 0021 | E5 Consolidation | Preserve the standalone baseline and exercise optional consumer integration, accepted in the hosted x86_64 profile |

Prioritize 0002 and 0005 for E1; run 0001 in parallel where resources permit; use 0010, 0004, 0008 and 0007 to challenge compute assumptions. CPU inference and runtime integration need not wait for compute PoCs. Close compute issues with documented evidence and limitations, not production drivers. No stable inference ABI until relevant experimental gates pass. IDs are internal research identifiers, not GitHub issue numbers.

## Deferred research — Out-of-Core Inference and MoE expert streaming

Owner requested preservation of this research insight on 2026-12-17. Investigate whether native Inference can execute models larger than available physical RAM by keeping only a bounded working set resident. In sparse Mixture-of-Experts (MoE) models, the router selects a subset of experts at each layer/token; inactive expert weights can remain in the model file, be read on demand, and be evicted from a bounded cache. Preserve the original routing and selected expert computation; this is not expert pruning or substitution. Compare OS-backed memory mapping, explicit layer/tensor streaming (including dense models), and explicit expert streaming. Do not assume Linux-style demand-paged mmap, swap, accelerators, or any particular filesystem behavior on AROS.

Research references (not qualified dependencies or implementation commitments):

- [llama.cpp PR #25294](https://github.com/ggml-org/llama.cpp/pull/25294) — explicit routed expert streaming from GGUF, bounded cache and asynchronous reads; open at the time of research.
- [llama.cpp PR #33248](https://github.com/ggml-org/llama.cpp/pull/33248) — proposed disk-backed host expert cache; [upstream MoE cache documentation](https://github.com/ggml-org/llama.cpp/blob/master/docs/moe-cache.md).
- [Swap-MoE](https://github.com/ek15072809/Swap-MoE) — experimental llama.cpp-derived CPU-only SSD streaming; reported results require independent reproduction.
- [Flash-MoE (C/Metal)](https://github.com/danveloper/flash-moe), [FlashMoE cache research](https://arxiv.org/abs/2601.17063), [MoE-Infinity](https://arxiv.org/abs/2401.14361), [SSD-LLaMA](https://arxiv.org/abs/2609.18110) and [LLM in a Flash](https://arxiv.org/abs/2312.11514) — complementary systems and research on out-of-core execution, caching and prefetch.

When revisited, investigate the pinned llama.cpp/GGML version and newer upstream alternatives; native positional reads with 64-bit offsets (including dos64 Seek64/Read64 feasibility, concurrency and actual filesystem limits); CPU-first bounded expert caching, eviction and optional prefetch; large-file and endian-independent model handling; and potential applicability to other inference backends. The existing E4 admission policy accounts for full model weights; any future out-of-core profile must instead explicitly budget resident weights, expert/tensor cache, KV/session state, execution and I/O buffers, and system reserve, while retaining the current resident-mode baseline. Require native qualification against a fully resident reference, bounded peak memory, I/O throughput and latency, token/s, cancellation, failure/cleanup and repeatability; hosted results must not be assumed to qualify bare-metal AROS.

Keep Passarela independent: MODELS: and conventional GGUF paths remain directly usable; optional managed-artifact leases must cover any deferred reads. Inference owns resource admission/lifetime and the backend owns expert selection and weight access. Distinguish weight streaming from output token streaming and artifact downloads. No new dependency, format, ABI, kernel change, or implementation is authorized by this entry. This is deferred research only, with no change to Express, J0/J1, voice, or other approved priorities.

**Present architectural constraint (owner direction, 2026-12-17):** current design and Express contract decisions must preserve the option of future out-of-core backends, even though implementation remains deferred. In particular, full weight residency is a current backend/profile property, not a universal Model or admission invariant. Apply the [architecture compatibility guidance](architecture.md#preserve-out-of-core-execution-as-an-architectural-option) in reviews of affected contracts before freezing them; preserve existing resident-mode qualification and avoid speculative implementation or a new Express delivery gate.

## Deferred research — Model training, adaptation and personalization

See [strategy and concrete Voice cases](model-training.md). Preserve the distinction between enrollment/reference conditioning, offline weight training or fine-tuning (including LoRA), model conversion, and existing adaptive/online learning. Reuse W7, TB5, VO2/VO3/VO5 and SNN/LIF milestones rather than creating duplicate delivery tracks. Investigate reproducible host-side, optional native and explicitly authorized remote approaches, model/adapter validation and direct or Passarela-managed artifact lifecycle. This is deferred cross-cutting research and compatibility guidance; no new training library, public ABI, implementation start or change to Express priorities is implied.

## Next delivery

The owner approved the following execution order.

1. Complete the CPU-only ONNX Runtime port on hosted x86_64 with the qualified central toolchain and SDK.
2. Regularize the reproducible recipes for the remaining external ports.
3. Implement a unified inference.library build, preferably a Makefile with explicit platform and profile targets. Resolve dependencies, acquire and verify sources, apply patches, build the required ports, and produce the final artifacts.
4. Update the README to describe demonstrated capabilities and the unified build procedure.
5. Resume the integrated voice roadmap.

The unified build will supersede the existing build recipes in full. Incorporate the source acquisition, integrity verification, preparation, dependency and compilation procedures for every port into the automated build. Before removing redundant recipes and scripts, verify functional equivalence and build from a clean clone. Keep the patches, manifests, licenses and relevant technical evidence in the repository. Git history retains the superseded procedures.

Step 1 was accepted within its demonstrated static CPU profile. Step 2 was accepted for the qualified hosted x86_64 ports. Step 3 passed clean-clone builds of both hosted profiles and native regressions. The owner accepted the README refresh at `07cda1d` and resumed the voice roadmap with VO6 JVscribe replay, now qualified through inference.library on hosted x86_64. Legacy image-build migration and other AROS bench maintenance remain deferred. [Voice roadmap](voice-roadmap.md) [Port inventory](../AI_context/issues/ISSUE-0024.md) · [Unified build](build.md)

[ISSUE-0020](../AI_context/issues/ISSUE-0020.md) is closed following E4
acceptance. aros-agents D4 was accepted at `4e9bdb9` in its hosted loopback
profile. E5 is complete in its documented hosted x86_64 profile.
[Qualification and limits](e5-qualification.md) ·
[ISSUE-0021](../AI_context/issues/ISSUE-0021.md)

The next priority is the architectural investigation of Pestinha, a native
AROS agent application in the independent `aros-pestinha` repository.
Its use of inference.library, agents.library and mcp.library will provide
evidence of concrete integration gaps and inform each library's priorities.
E6 follows this application work. Its planned modality scope and the
other pending roadmap items are retained. Parallel backend execution
remains a separate opportunity requiring runtime and resource evidence.
The MCP checkpoint and its existing deferrals stay in effect.

The Pestinha P3 probe establishes a consumer-scale native SNN baseline.
The full model ran through both request interfaces, and estimates for
execution and learned-state costs are preserved for later resource
qualification. Exact external-draw replay is a diagnostic capability of
the host engine. It is outside the present public SDK. Prioritize further
SNN diagnostics, persistence or throughput work only from live application
measurements and a concrete contract need. The remaining E6 modalities stay paused. [Consumer evidence](https://github.com/JJDSNT/aros-pestinha/blob/01a7ed9/docs/evidence/p3-hosted/README.md)

## Inference Express — KITTY reference delivery

Owner direction (2026-12-16): deliver robust support for the actual
agent-backed [KITTY](https://github.com/JJDSNT/aros-kitt) Workbench
assistant jointly with [Agents Express](https://github.com/JJDSNT/aros-agents/blob/main/docs/express-roadmap.md).
This is the application-driven Express focus within the existing
E/VO roadmap, not a new numbering scheme, reduction of the full vision,
or reopening of E1–E5. The [Sapience joint gate](https://github.com/JJDSNT/aros-sapience/blob/main/docs/express-roadmap.md#joint-functional-acceptance)
defines integrated product acceptance. Preserve the standalone Shell voice
client as a control and support native Inference without Agents.

**Start gate:** [J0 in the joint execution roadmap](https://github.com/JJDSNT/aros-sapience/blob/main/docs/kitty-express-joint-roadmap.md#j0--prerequisites-finish-the-existing-inference-intervention-first)
owns the prior commitments and closure criteria. No new joint implementation
before the owner accepts the baseline and authorizes work. Preserve
standalone controls and branch evidence. **At J0 exit, review the
[Sapience Voice Express](https://github.com/JJDSNT/aros-sapience/blob/main/docs/voice-express-roadmap.md) before choosing the next Inference Express
increment.** Use its requirements to stabilize the provider contracts
first; VE1–VE2 and the Inference-side VE3 handoff are the Inference Express
work itself, not separate deliveries.

The [J1 contract-readiness checkpoint](https://github.com/JJDSNT/aros-sapience/blob/main/docs/kitty-express-joint-roadmap.md#j1--matched-native-foundation-and-reusable-stages)
defines when Agents can begin consuming the corresponding native provider.
Inference is responsible for:

- The generation SDK handoff (VE3 producer side): explicit supported options
  and ChatML compatibility where required, stable Model/Session/Request
  lifetime/admission, bounded partials, cancellation/completion, prefix reuse
  and native direct tests. Keep templates and conversation above Inference.
- The independent acoustic provider handoff (VE1–VE2): use existing
  VO0–VO13 / ISSUE-0022 evidence; extract only required native STT, TTS,
  wake/capture, playback/streaming and profile contracts. Prove without
  an implicit LLM turn and retain the standalone complete-turn control.
- Provider resource evidence: admitted co-resident voice/cognitive models
  where supported, backend contention, lifetime/cleanup and failure
  controls. Extend the J0 evidence only for changed or missing contracts;
  no forced expunge, duplicate runtime, or unbounded retention.

Once the relevant qualified provider contract is accepted, collaborate
with Agents on the corresponding native consumption tests in VE3–VE5;
do not require completion of the independent Inference E7a/E7b
OpenAI-compatible provider-side serving roadmap. Maintain direct MODELS:
and optional Passarela lease/selection compatibility established in J0.
Voice implementation details remain in [VO0–VO13](voice-roadmap.md);
joint product/qualifying evidence is recorded once in Voice Express/VE7
and referenced by J5. Preserve E6 non-voice deferrals, SE2 deferral,
reproducible builds, priority endianness audit and prior acceptance limits.
No code/ABI changes or implementation start authorized merely by this plan.

## Integrated voice

The [Sapience Voice Express](https://github.com/JJDSNT/aros-sapience/blob/main/docs/voice-express-roadmap.md) governs the coordinated VE1–VE7 delivery. VE1–VE2 and the generation SDK provider handoff are Inference Express work under J1, with VO12/VO13 agent integration following accepted relevant contracts. Preserve the independent Voice module and existing VO roadmap.

Owner direction (2026-12-16): the [formal native voice module boundary](voice-architecture.md#formalized-native-voice-module) is part of KITTY Express. Reuse the already modular voice implementation; officialize consumer-facing independent STT/TTS, audio and lifecycle contracts and keep agent cognition outside voice. Qualify existing separations before refactoring; no new library/ABI or provider expansion required. J0 and a stabilized inference SDK precede Agents integration.

The owner authorized the [VO0–VO13 voice roadmap](voice-roadmap.md) under [ISSUE-0022](../AI_context/issues/ISSUE-0022.md). Voice starts alongside Pestinha with replay and native speech exploration. Other E6 modalities and deferred MCP work remain paused.

## Next increment: build system evolution

Recorded by the owner on 2026-12-13. When the current conversational
increment (full-duplex KITTY with a Portuguese wake phrase) closes, the
next aros-inference increment is dedicated to evolving the build system,
continuing [ISSUE-0026](../AI_context/issues/ISSUE-0026.md). The aim is
to cut unnecessary rebuilds and make the development and qualification
cycle more efficient, while keeping builds correct and reproducible. The
implementation alternatives will be investigated then, for the build
system as a whole and not only the ONNX Runtime cases observed so far.
This work has not started, and it does not change the focus on closing
the conversational delivery. ModelHub remains a separate sibling
direction under ADR 0002.

## Functional delivery strategy

The complete inference roadmap remains the governing scope. Functional delivery roadmaps progressively implement and qualify its capabilities through concrete, valuable AROS applications; they do not replace or narrow the overall roadmap. Specialized sub-roadmaps organize complex dependencies. Map each delivery to the parent capabilities and retain reusable results and outstanding scope.

## Computer vision (planned, not activated)

The owner approved documenting [CV0–CV15](computer-vision-roadmap.md), culminating in native facial biometric login. [OpenCV OC0–OC5](opencv-roadmap.md) is a subordinate roadmap, not a separate E6 modality. See [research](computer-vision-research.md), [architecture](computer-vision-architecture.md) and [authentication requirements](facial-authentication.md). Voice remains the active delivery; existing Pestinha and MCP sequencing and other E6 deferrals are unchanged. Implementation requires separate authorization.

For later visual modality work, evaluate the [candidate Visual capability boundary](architecture.md#visual-capability-boundary-candidate-deferred) as a logical peer of Voice, covering separable Vision, Graphics/image generation and Video concerns. This is a deferred architectural hypothesis, not a new delivery roadmap, packaging decision or start authorization; reuse CV/E6/E7 milestones and preserve Express/voice priorities.

## Future modality coverage

- Computer vision, including classification, detection and segmentation.
- Image generation, including diffusion and intermediate previews.
- Speech recognition and synthesis, with bounded audio chunks and timing metadata.
- Audio and music generation, including incremental output.
- Video understanding and generation, with frame sequences and temporal context.
- Multimodal models and pipelines combining text, image, audio or video.

These are future backend capabilities. Their contracts should share lifecycle and resource rules while preserving modality-specific data and execution controls. Compute and optional agent integration remain separate tracks.

## E7 — Inference Services and API Interoperability (optional)

E7 is an optional application/service layer above inference.library, not a prerequisite for E4, E5, E6 or Compute. A bounded language-service prototype may follow E4 acceptance without waiting for all multimodal backends. Implementation requires separate approval.

| Candidate stage | Scope |
|---|---|
| E7a | Native standalone HTTP inference server and model catalog |
| E7b | OpenAI-compatible inference subset and streaming |
| E7c | Ollama-compatible inference subset and streaming |
| E7d | Anthropic Messages-compatible subset, subject to demand |
| E7e | Optional mDNS/DNS-SD service discovery |
| E7f | Service administration and expanded operational controls |
| E7g | Research an independent workflow execution component with bounded typed graphs, usable by native applications and agents |
| E7h | ComfyUI API/workflow adapter over the independent executor, limited to supported nodes |

Authentication, safe loopback defaults, explicit network exposure, bounded requests and resource quotas are prerequisites for network-facing operation, not deferred to E7f. Compatibility is versioned and capability-based, not a promise of full API parity. See [architecture](architecture.md#optional-inference-services-e7).

E7g/E7h depend on the relevant E6 backend capabilities, not completion of every modality. Start with a small reproducible graph and explicit node mappings. ComfyUI is a de facto interoperability reference, not a formal standard or a commitment to port its Python runtime or custom-node ecosystem. See [workflow architecture](architecture.md#optional-audiovisual-workflows-e7g-e7h).

E7g is an incubation/research milestone, not ownership of a general workflow engine by the inference runtime. Evaluate an independent reusable component before selecting packaging; a server-local prototype is acceptable, but no new library or repository is mandated. Agent orchestration remains separate.

## Shared model namespace (accepted 2026-12-14)
MODELS: is the shared default assign, including multiassigns and explicit user paths. Conventional model files and directories remain freely organized and directly loadable. Each physical MODELS: root may contain an isolated managed OCI Image Layout under a reserved child directory (provisional name Passarela/), with ModelPack packages and complementary SQLite catalogs. Passarela can discover and catalog conventional models in place without assuming ownership, copying or conversion. Inference does not open those catalogs or require OCI, ModelPack or SQLite; applications may load native paths/bytes directly or obtain resolved paths/components and a lease from Passarela. Conventional discovery must exclude identified managed subtrees and internal blobs; optional application-level aggregation distinguishes conventional, externally cataloged and managed identities without duplicate entries. Remote references do not require local weights. No PASSARELA: compatibility fallback is required. This does not change active Inference priorities or freeze an ABI.


## Passarela Express II coordination

See [preliminary integration review](passarela-integration-review.md) for E5/E7 conventional alignment, E9–E11 compound assessment, E12 lease coordination and E13 hybrid qualification. Existing priorities and milestones remain unchanged; no mandatory reverse dependency or speculative ABI changes.

## Intermediate discovery, routing and scheduling research (2026-12-18)

See [research checkpoint](inference-routing-research.md) for the current-source review, optional model resolution/candidate handoff hypotheses, provider discovery and live telemetry, Auto-Routing references, OIP V2 feasibility, native multi-client/SMP considerations and open experiments R1–R8. ISSUE-0012 and ISSUE-0013 track the research under M3/M5/M6/M8/M10 and Passarela MM7/MM9/MM12; E7 is an optional protocol consumer, not the exclusive scheduling path. Preserve ADR 0002, direct loading, independent libraries and existing Express/Voice priorities. No new milestone, ABI, dependency direction, implementation or compatibility promise is approved by this checkpoint.

## Endianness independence — priority audit (pending)

Owner-directed cross-cutting work item (2026-12-16), governed by [aros-sdk POLICY.md, section 7](https://github.com/JJDSNT/aros-sdk/blob/main/POLICY.md#7-endianness-independence). It is an explicit retrospective audit and a design constraint for new/changed work; it does not alter accepted milestones, their qualification scope, or the approved Express cutoff.

- [ ] Inventory and review pinned inference backends and model loaders (GGUF, ONNX and relevant formats), tensor/quantization representations, floating-point and audio sample data, model metadata, runtime configuration and native library interfaces; preserve the existing m68k probes as partial evidence. Separate own code, port/adaptation code and pinned third-party dependencies; identify byte-order contracts and implicit host-order assumptions.
- [ ] Record findings with exact affected source revisions and minimal regression cases; schedule and correct confirmed defects within the appropriate workstream rather than introduce speculative conversions or duplicate formats.
- [ ] Verify canonical byte vectors, relevant interoperability and regressions on little-endian and big-endian runtimes with the applicable SDK; report any unavailable target as pending with its blocker, not as qualified. Preserve existing accepted evidence and document new evidence in the project tracker.

Audit status: pending. Existing validation remains valid only for its documented scope. No new implementation authorization or change of delivery priority is implied.
