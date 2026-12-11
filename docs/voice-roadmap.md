# Integrated voice roadmap — VO0–VO13

VO7 qualifies the prephonemized neural replay of Piper Faber pt-BR through the optional `tts` profile of inference.library on hosted x86_64. Three phrases matched Linux sample counts at 22,050 Hz, with dynamic duration, exact native repeatability and safe short-buffer rejection. Native phonemization, playback and the parallel conventional and speech.device tracks remain open. [Piper Faber evidence](../AI_context/research/2026-12-11-piper-faber-inference-library.md)

VO6 now demonstrates native Brazilian Portuguese PCM replay through the optional ORT CPU backend of inference.library. Both locked JVscribe samples matched Linux CTC decisions and transcripts on hosted x86_64 with the kernel from AROS PR #2659. Live recognition, causal streaming, long-file handling and broader qualification remain open. [Integrated JVscribe evidence](../AI_context/research/2026-12-11-jvscribe-inference-library.md)

The live hosted AHI KWS slice extends the qualified AHI/VAD input. Controlled model substitutions, gap recovery and replay passed. [AHI KWS evidence](../AI_context/research/2026-12-09-kws-ahi.md)

The hosted AHI capture and VAD slice now runs through the driver from PR #2620, with live monitor endpointing and replay parity. [AHI/VAD evidence](../AI_context/research/2026-12-09-ahi-vad.md)

2026-12-09. The owner authorized voice implementation under [ISSUE-0022](../AI_context/issues/ISSUE-0022.md). VO0–VO13 govern execution. The individual milestones in the research documents supply technical detail. Their earlier voice implementation hold is superseded. Pestinha remains an independent priority and the other E6 modalities and MCP expansion remain paused.

VO0 is active. Replay exercises portions of VO1–VO8 and VO11 source investigation has started. VO8 remains open after native SpeexDSP and AEC3 replay, explicit delay calibration and early SNN/language coexistence. Piper Faber synthesis, JVscribe transcription and trained KWS graph selection have host proofs. WebRTC GMM VAD has a native replay proof. [Initial audit](../AI_context/research/2026-12-09-voice-vo0.md) · [Current experimental evidence](../AI_context/research/2026-12-09-voice-native-increment.md)

Priority is the first native KWS branch and independent VAD endpointing and capture investigation. Native fixed-window PCM replay, IFG1 model substitution and coexistence are demonstrated, with continuous timing and live audio pending. Piper and JVscribe drive later tensor and buffer requirements. The first half-duplex conversation can proceed independently of KWS, agents and VO8. [Neural replay and buffer evidence](../AI_context/research/2026-12-09-voice-fixed-graph.md)

The paced native replay now measures eligible-request delay, backend-lock wait, service time and missed/recovered windows. VAD endpointing is demonstrated on replay, and AHI capture still needs a record-capable mode. Native trained-operator probes for Piper and JVscribe constrain typed dynamic bindings before a backend decision. [Timing and operator evidence](../AI_context/research/2026-12-09-voice-latency.md)

## Model selection and boundaries

Preserve inference.library Model/Session/Request ownership, backend capability discovery, typed tensors, bounded asynchronous requests and terminal completion after quiescence. Voice is a consumer layer, not a second inference runtime. Conventional DSP and native speech.device remain independently usable. No mandatory agents/MCP, new library, repository, public ABI or universal graph IR.

A voice capability descriptor identifies capability, adapter/version, model artifact identity/digest, supported backend/format/precision, language, input/output semantics, streaming mode, frontend/tokenizer/decoder requirements, state/reset rules, optional features, resource limits and rights. Distinguish model identity from engine identity; native/conventional engines need not expose neural Model handles. Catalog is metadata, not executable plugin loading. Validate descriptors against actual backend and adapter capabilities; reject incompatible selections explicitly. New models using a supported adapter need no core changes; new architectures may need new adapters or separately approved backend extensions.

A Voice Profile is a declarative selection of optional capabilities, exact model/engine identities, parameters, language and resource policy. Allow explicit per-capability selection, independent sessions, multiple KWS detectors and distinct profiles across clients. No silent substitution; fallback only by explicit policy and report effective selection. Example profiles (unqualified): conventional VAD/SpeexDSP/eSpeak; neural microWakeWord/Silero/JVscribe/Piper; hybrid native speech.device with independent STT/KWS. No claim these models run on AROS. Vosk is a comparison, not proven low-memory. Profile change validates and admits resources before activation where possible; drain old sessions and reject stale generations; failed transition must have documented recovery, never free in-flight state. Shared immutable models only where backend supports it; mutable state per session.

## Milestones

| ID | Scope and acceptance evidence | Detailed references |
|---|---|---|
| VO0 | Pin sources/models/licenses, native speech and AHI audits, operator/state contracts, host fixtures and platform budgets | W0, TA0, TB0, S0, V0, A0 |
| VO1 | Common internal PCM/file/replay contracts, sample clocks, bounded queues, resampling, discontinuity and ownership; qualify live capture incrementally | W3, S5, TB4, V3, A3, I0–I1 |
| VO2 | Capability descriptors/catalog, explicit engine/model selection, adapter validation and unsupported-selection errors; prove two compatible model identities without core changes | W1–W2, TB1, S1–S2, V1, A1 |
| VO3 | Minimal sessions/profiles, independent capability use, bounded async lifecycle and admission; refine against real adapters rather than freeze speculative API | W4/W6, TB6, S7, I0 |
| VO4 | Conventional VAD first, neural comparison, endpointing and selection | V1–V4 |
| VO5 | Replay then live KWS, configurable phrases and multiple detectors | W1–W8 |
| VO6 | Native STT, pt-BR, causal streaming and long-file modes separately qualified | S1–S7 |
| VO7 | Native speech.device client and independent conventional/neural PCM TTS tracks; neither excludes the other | TA1–TA4, TB1–TB7 |
| VO8 | AEC replay and own render reference, optional NS/AGC, verified live duplex and clock alignment | A1–A3/A5 |
| VO9 | Shared capture and half-duplex conversation with explicit playback gating, no agent required | I1–I2, W8, TB7, S7 |
| VO10 | Qualified full duplex and barge-in, cancellation to silence, near-end preservation, stale output rejection | A4, I3 |
| VO11 | Optional bidirectional speech.device/SPEAK interoperability: native engines as targets and generic inference TTS provider as interface; subject to feasibility/upstream agreement | TX, TA0/TB0 early investigation |
| VO12 | Optional consumers Pestinha, agents, Cine Toaster; no mandatory MCP or agent dependency | TA3, W6, TB6, S7 |
| VO13 | Resource/quality/lifecycle/rights/SDK qualification, multi-client contention and packaging/API review | W9, TA4, TB8, S8, V4, A5, I4 |

## VO11 — Bidirectional speech interoperability

The intended architecture is optional, bidirectional interoperability between the AROS speech.device API and the inference.library voice consumer layer. Neither infrastructure is required to replace the other. Preserve standalone Narrator operation and the existing classic APIs.

- **speech.device as interface:** a generic optional provider exposes compatible TTS engines from the inference voice catalog to speech.device and SPEAK:. Adding a supported synthesizer (e.g. Piper, Flite or Kokoro, subject to qualification) should not require engine-specific changes to speech.device or SPEAK:. The provider translates metadata, parameters, requests, errors and lifecycle, rather than hardcoding individual engines.
- **speech.device as target:** the inference voice layer discovers and selects native speech.device engines (initially Narrator) through its public API. Playback-only engines remain useful for ordinary speech; do not advertise PCM or full-duplex capabilities unless supported and qualified.
- **Application choice:** speech.device remains a valid system-level TTS API even for modern applications. Direct use of the inference voice layer is an alternative for PCM ownership, coordinated STT/KWS/VAD/AEC, model selection and conversational control. Pestinha and other consumers may choose either or compose both according to measured latency, resources, cancellation, lip-sync, user voice preferences and audio routing. No API choice is mandated for VO12 now.

Source inspection on 2026-12-10: [speech.device implementation](https://github.com/aros-development-team/AROS/blob/master/workbench/devs/speech/speech.c), [public header](https://github.com/aros-development-team/AROS/blob/master/compiler/include/devices/speech.h) and [device documentation](https://github.com/aros-development-team/AROS/blob/master/workbench/devs/speech/README.md). SDCMD_QUERY and SPEECHA_Engine already express multiple engines, but the current catalog contains only Narrator and CMD_WRITE dispatches directly to NarratorSpeak. A shared worker serializes requests. SCSink already supplies internal PCM callbacks, currently routed to audio.device; no public PCM output or external provider registration is established. The existing normalization is English-specific and must not be imposed on other engines.

### Transparent forwarding and terminal execution

Separate default/alias resolution, forwarding and terminal engine execution. A forwarded request must preserve the selected destination identity and negotiated parameters. An explicit terminal engine request must execute that engine without resolving the caller's default TTS selection again.

For example, an inference voice profile may select the speech.device system default, which in turn selects Piper exposed by the inference provider. The valid route is:

`inference voice (system default) -> speech.device (Piper) -> inference provider (explicit Piper engine) -> Piper model`

The same infrastructure appears twice, but the request progresses to a concrete executor. This is intentional and allows applications to respect system voice preferences even when the selected engine originates in inference.library. Do not hide or reject an engine merely because it was re-exported by the other infrastructure. Narrator remains a separate native engine, not a synonym for speech.device.

Reject only invalid routes, such as mutually recursive default/alias selections without a terminal destination. Distinguish resolution state and operation from component identity when checking routes; keep resolution bounded. Avoid holding execution gates or blocking workers needed by a legitimate return path. Preserve request correlation, cancellation, output ownership and exactly one playback owner across forwarding. Qualify direct Narrator and direct neural execution, both interoperability directions, the valid round-trip route above, and an invalid recursive-default configuration. The concrete routing and scheduling mechanism remains subject to implementation evidence and upstream agreement.

Proposed investigation and acceptance slices (not new mandatory sequential milestones):

- **VO11-A:** consume native engines using explicit selection, capability negotiation, asynchronous Exec I/O and request-scoped AbortIO; retain buffers/tags until reply and verify completion, error mapping and independent operation without neural models.
- **VO11-B:** investigate upstream-compatible generic dispatch and optional provider discovery/loading; preserve existing API behavior, metadata lifetime and Narrator fallback when no provider is installed. Provider ABI and mechanism remain open, subject to upstream agreement.
- **VO11-C:** expose compatible inference TTS engines through one generic provider. Demonstrate two distinct engine identities and adding a compatible engine without speech.device/SPEAK: source changes. No mandatory inference dependency in AROS.
- **VO11-D:** investigate optional bounded PCM output, format/rate negotiation, backpressure, cancellation and render-reference ownership. Preserve automatic playback for existing clients; do not equate playback completion with PCM availability or qualified AEC.
- **VO11-E:** qualify both directions together, including origin-qualified identities, transparent forwarding, explicit terminal engine selection and rejection of actual resolution cycles. Allow consumption of re-exported engines and legitimate reentry into either infrastructure; revisiting a component is not itself a cycle. Avoid waiting on the same serialized worker or holding the shared inference execution gate across external I/O. Test absent providers, incompatible capabilities, concurrent clients, cancellation/drain, unload and stale metadata, and standalone legacy behavior. No silent fallback or duplicate playback.

These are design goals, not implemented capabilities. Keep voice as a consumer layer over the existing inference core; do not freeze a new public ABI or require a new library based on this investigation. VO11 remains independent of VO6/VO10 acceptance and upstream-dependent work must not block native STT/TTS progress.

## Sequencing

VO0 precedes qualification. VO1–VO3 are incremental foundations developed with actual replay adapters, not a large framework prerequisite. VO4–VO8 may progress in parallel with host/replay work and relevant foundations. VO9 requires qualified capture, STT/TTS and appropriate endpointing; KWS optional (push-to-talk valid). VO10 requires VO9 plus qualified AEC/render reference and cancellation; no system-wide AEC claim. VO11 investigation begins in VO0, independent of VO10; failure does not block other deliveries. VO12 can begin with any qualified capability. VO13 qualifies implemented scope and records unsupported optional features, not a requirement that every candidate or TX succeed. No forced linear ordering or duplicate acceptance work.

## Cross-cutting acceptance

Prove compatible model substitution without consumer source changes; two independent KWS models and sessions; explicit language/feature negotiation; conventional operation without neural backend; invalid descriptor/model/profile rejection; safe profile transition and rollback/recovery; bounded queues and memory, cancellation/drain, stale generation rejection; voice plus SNN/generation contention measured against shared execution gate (concurrent admission does not imply parallel kernels). Test host reference then matching hosted x86_64 SDK/image; physical m68k, SMP and hardware duplex not qualified by hosted replay. Freeze numeric budgets after baselines. Preserve component-specific WER/CER, false accepts/rejects, intelligibility, endpoint latency, RTF, ERLE and double-talk metrics.

See [integrated architecture](voice-architecture.md), [KWS](wake-word-roadmap.md), [TTS](tts-roadmap.md), [STT](stt-roadmap.md), [DSP](voice-dsp-research.md), [inference architecture](architecture.md) and [project roadmap](roadmap.md).

See [voice and agents cooperation](voice-agents-integration.md) for VO12/VO13 native perception/action adapter, D2/D3 lifecycle and authority, model selection and coexistence evidence. No new milestone or dependency.
