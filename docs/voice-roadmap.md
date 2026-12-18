# Integrated voice roadmap — VO0–VO13

## Cross-repository Voice Express

The [Sapience Voice Express](https://github.com/JJDSNT/aros-sapience/blob/main/docs/voice-express-roadmap.md) workstream coordinates the owner-approved next voice/Agents/KITTY direction. Preserve VO0–VO13 and their evidence. After accepted J0, review Voice Express; VE1–VE2 qualify the independent Voice module as J1 Inference Express provider work, and the relevant accepted native provider contracts trigger consumer adaptation (VE3 matches the cognitive SDK); VE4 recovers native agent perception/action (VO12), VE5 supplies reusable conversational capability in Agents, VE6 makes KITTY its reference consumer, and VE7 covers VO13 qualification. No new technical VO numbering or implementation start by this record. The original standalone application-composition work below is historical baseline and remains a non-agent control.

## Qualification and open work through VO8

Published evidence is scoped to hosted x86_64 unless stated. The status
describes the milestone as a whole. Each row distinguishes tested
capabilities, remaining qualification and implementation gaps.

| Stage | Status | Qualified scope | Open qualification | Implementation pending |
|---|---|---|---|---|
| VO0 | Partial | Source, SDK, PCM and driver audits, two host Flite voices, native speech catalog query, pinned STT/TTS/AEC fixtures | Broader corpus, platform budgets and candidate redistribution review | Complete capability inventory for remaining native and conventional engines |
| VO1 | Partial | Bounded PCM replay, 16 kHz AHI capture and monitor/replay gap handling on the PR #2620 build | Physical input, upstream image baseline, other routes and architectures, source discontinuities inside ALSA | Shared multi-consumer capture and render stream ownership, general resampling and timestamp propagation |
| VO2 | Partial | Explicit IFG1 model selection and replacement across two trained KWS models, explicit ORT backend selection and independent AEC controls | Cross-client and cross-engine compatibility matrix | Runtime voice catalog, capability descriptors and policy-driven profiles |
| VO3 | Partial | Existing Model/Session/Request lifecycle, three interleaved KWS sessions and bounded replay/teardown | Voice multi-client admission, sustained operation and residual backend contention | Declarative profiles, profile transitions and voice-specific I/O ownership above inference.library |
| VO4 | Partial | WebRTC VAD endpoint onset/end, replay parity, live AHI monitor gap handling and missing-input cleanup | Microphone, noise and speech variability, tuning and resource limits | Neural VAD comparison and pluggable selection |
| VO5 | Partial | Two trained KWS models in PCM replay and controlled live AHI, substitution, isolation, rejection and gap reset | Held-out real speech, accents, noise and confusables, continuous cadence and load | General multi-detector service and configurable activation phrases |
| VO6 | Partial | Native JVscribe pt-BR replay through `stt`, Linux transcript/frame parity for two samples, typed dynamic bindings | Corpus WER/CER, long-input resource budgets and deployment portability | Live STT, causal streaming, partials, long-file segmentation and timestamps |
| VO7 | Partial | Native Piper Faber pt-BR from UTF-8 and prephonemized replay through `tts`, Linux token/PCM parity, dynamic duration, short-buffer rejection and release | Playback lifecycle, stochastic controls, held-out quality and resource ceilings | Standalone conventional synthesis path, speech.device client qualification beyond catalog, long-text segmentation and streaming/playback service |
| VO8 | Partial | Native replay with fixed and floating SpeexDSP and WebRTC AEC3, selectable controls, delay and resource observations | Local speech preservation, delay extremes, convergence, stream transitions and recorded-room/live duplex acoustic tests | Integrated render-reference and delay alignment path, production selection and lifecycle policy |

A native AHI duplex transport passed separately on the qualified branch
from PR #2620. VO8 remains open for acoustic duplex qualification. The
AEC replay measured 128 samples of AEC3 delay and missed the synthetic
gate at 0 and 150 ms first-tap settings. The SpeexDSP 12,288-byte
difference was traced to three DOS file buffers. Keep all three engines
available for comparison.
[VO0 audit](../AI_context/research/2026-12-09-voice-vo0.md) ·
[AHI/VAD](../AI_context/research/2026-12-09-ahi-vad.md) ·
[Live KWS](../AI_context/research/2026-12-09-kws-ahi.md) ·
[JVscribe](../AI_context/research/2026-12-11-jvscribe-inference-library.md) ·
[Piper Faber](../AI_context/research/2026-12-11-piper-faber-inference-library.md) ·
[AEC measurements](../AI_context/research/2026-12-09-voice-native-increment.md)

## Active work

**Architectural decision (2026-12-16):** [formalize the existing native voice module](voice-architecture.md#formalized-native-voice-module). Do not remodularize components already separated. Independent capability contracts and tests (including transcribe-only and speak-only without LLM) belong to the planned joint native foundation and integration checkpoints; the baseline standalone complete-turn worker stays as control. The agent-backed KITTY uses voice and Agents independently; physical library packaging remains deferred.

**Owner direction (2026-12-16):** the Express reference product is robust agent-backed KITTY, jointly with Agents Express. See [Inference Express](roadmap.md#inference-express--kitty-reference-delivery) and the [joint acceptance criteria](https://github.com/JJDSNT/aros-sapience/blob/main/docs/express-roadmap.md#joint-functional-acceptance). The [proposed joint roadmap](https://github.com/JJDSNT/aros-sapience/blob/main/docs/kitty-express-joint-roadmap.md) places closure of the existing voice increment and prior Inference commitments in J0 before new joint integration. The original standalone Shell path below is preserved as a qualified control and for non-agent clients; KITTY's delivered interaction path consumes the optional native Agents conversational capability, which composes independent reusable voice stages without a second generation. The Voice module remains independently consumable. AG-UI experimentation and SE2 qualification are deferred from this Express; no audio transport or protocol requirement in the product's native path. Prioritize reusable capture/STT/TTS and playback stages independent of a required direct model-generation turn, current generation SDK compatibility, resource admission and lifecycle, voice/wake/rearm/interrupt controls and native KITTY integration. Do not duplicate voice services or make Agents mandatory for standalone client use. VO0–VO13 and all historical evidence remain; no unrelated E6/MCP work is activated.

The next integrator is a native AROS hosted x86_64 Shell application
for open-ended Brazilian Portuguese voice conversation. It uses the
inference.library ABI and native AROS services directly. Application
code owns admission, dialog history, model selection and audio I/O.

The acceptance path starts in passive wake-word listening, opens a
VAD-delimited capture turn, runs JVscribe, generates a new reply with a
local language model, phonemizes the generated text and plays Piper
PCM through AHI. Exercise at least two past-context-dependent turns
and an interruption during playback that leads to a new user turn.
Include negative wake, silence, stale output and reset controls.
Agents and MCP are independent of this application.

Prioritize blockers exposed by that path. Use prior narrow KWS, AHI,
VAD, STT, TTS and barge-in evidence as component baselines. Validate
the dialogue loop with Shell text and the reproducible native pt-BR
phonemizer while investigating multilingual model suitability, the memory
budget for co-resident stages, and contention under live capture.
Use serial ownership where evidence supports it, then test overlap
needed for wake listening and interruption. Keep generative policy,
linguistic processing and interruption coordination in the application.
The earlier milestones retain their open acceptance gates.

The Shell demonstrator now qualifies a two-turn Portuguese dialogue
with Qwen2.5 0.5B Instruct Q4_K_M in a 768 MiB hosted guest. The
application owns the ChatML template and turn history. The final check
confirmed a greeting, context recall, reset and library expunge. The
initial SmolLM2 and prompt controls remain documented. Broader response
quality, co-resident memory and interactive voice latency remain
open. [Model comparison and native evidence](../AI_context/research/2026-12-11-ptbr-dialogue-models.md)

The demonstrator has a native UTF-8 to PCM path for Piper Faber pt-BR.
An isolated eSpeak NG process creates sentence bindings, and the existing
ORT backend renders them through the optional TTS profile. Joining this
path to live dialogue and AHI playback remains open. [Native Piper text evidence](../AI_context/research/2026-12-11-piper-native-text.md)

The spoken Shell increment passed two generated Qwen replies through
native Piper and AHI playback, with monitor evidence and orderly teardown.
Live speech input and interruption remain open.
[Spoken Shell dialogue evidence](../AI_context/research/2026-12-11-spoken-dialogue.md)

Keep eSpeak NG as an external, replaceable phonemizer. Investigate
permissively licensed alternatives in a later increment, including
phoneme inventory, sentence boundaries and compatibility with Piper
Faber. The half-duplex dialogue uses the qualified eSpeak path.

### Workbench assistant

The product goal is a native Workbench assistant. Use the Shell client
to qualify the voice-session lifecycle before adding a GUI. Keep
conversation history, model selection and audio ownership in the
application. The GUI should receive state and transcript events from
an application-owned worker so Workbench stays responsive during
capture, generation and playback.

Step 1, automatic half-duplex rearm with bounded sessions and release,
is qualified. The owner delegated the remaining order on 2026-12-12
after the measured turn latency of 73 to 89 seconds:

1. Reduce generation latency. Qualify a SIMD llama.cpp build on the
   reference image with token parity and a CPU feature check, then
   reuse the session KV cache for the common prefix of consecutive
   requests. Done on 2026-12-12: AVX2 replies take 3 to 7 s on Qwen2.5
   1.5B in the hosted guest.
2. Move the dialogue core into an application-owned worker with a start,
   stop and reset control port and session-generation events. Qualify
   stop in capture, STT, generation, synthesis and playback on that
   channel, and discard results from sessions that have ended or reset.
   Priorities, in order: a predictable lifecycle, controlled interruption
   of every operation, consistent sessions and KV caches after stop or
   reset, release of all resources, and restart after stop or failure.
   Done on 2026-12-12 for the hosted spoken profile: `C:voice-worker`,
   with stop qualified in all six stages, reset, release and restart.
   [Worker](../AI_context/research/2026-12-12-voice-worker.md)
3. Run a physical microphone smoke test with per-stage latency before
   building the GUI.
4. Build the Zune client on the worker: explicit start action, visible
   listening and speaking states, transcript and reply display, model
   and device selection, and text input when audio is unavailable.
   Build it as the seed of KITTY in the sibling `aros-kitt` project.
5. Qualify a physical microphone and representative Portuguese
   interactions. Address the recognition and recall failures that
   affect usability.

Generation cancellation and playback abort have passed native Shell
controls. In the capture control, a stop sent to the parent left the
capture helper running until its 12-second deadline. Step 2 forwards
the request and verifies capture quiescence before the session reports
stopped. [Native stop controls](../AI_context/research/2026-12-11-dialogue-live-input.md#session-stop-toward-workbench) ·
[Latency findings and revised order](../AI_context/research/2026-12-12-dialogue-latency.md)

Wake-word activation and barge-in remain later increments. A manual
activation path is sufficient for the first Workbench prototype.

The controlled half-duplex Shell check completed two live AHI turns
with WebRTC endpointing, JVscribe and contextual Qwen replies rendered
by Piper. Independent monitor evidence and lifecycle checks passed.
Recognition errors, semantic recall, continuous interaction and a
physical microphone remain open. [Live dialogue evidence](../AI_context/research/2026-12-11-dialogue-live-input.md)

VO10 demonstrates concurrent AHI capture and Piper audio playback,
echo suppression and interruption of the active AHI write on the
controlled hosted Pulse monitor route. Echo-only caused no interruption
and JVscribe recognized the distinct near-end speech after barge-in.
Physical acoustic paths, interruption of an active synthesis request,
and conversational continuation after the interruption remain open.
[Duplex viability evidence](../AI_context/research/2026-12-11-vo10-barge-in.md)

VO9 qualifies one controlled native half-duplex turn. Its remaining
work covers live microphone timing, capture rearm across turns,
open-ended responses using the native phonemizer and endpointer-driven
admission. Its qualified turn provides the baseline for later integration.
[Half-duplex evidence](../AI_context/research/2026-12-11-half-duplex-ahi-voice.md)

Reopen earlier work only for a concrete blocker to the active milestone.
The text response policy, phonemization boundary and audio ownership
belong above inference.library. Open gates for the previous milestones
remain tracked here. Other E6 modalities and MCP expansion remain
paused. [ISSUE-0022](../AI_context/issues/ISSUE-0022.md)

## Model selection and boundaries

Preserve inference.library Model/Session/Request ownership, backend capability discovery, typed tensors, bounded asynchronous requests and terminal completion after quiescence. Voice is a consumer layer, not a second inference runtime. Conventional DSP and native speech.device remain independently usable. No mandatory agents/MCP, new library, repository, public ABI or universal graph IR.

A voice capability descriptor identifies capability, adapter/version, model artifact identity/digest, supported backend/format/precision, language, input/output semantics, streaming mode, frontend/tokenizer/decoder requirements, state/reset rules, optional features, resource limits and rights. Distinguish model identity from engine identity; native/conventional engines need not expose neural Model handles. Catalog is metadata, not executable plugin loading. Validate descriptors against actual backend and adapter capabilities; reject incompatible selections explicitly. New models using a supported adapter need no core changes; new architectures may need new adapters or separately approved backend extensions.

A Voice Profile is a declarative selection of optional capabilities, exact model/engine identities, parameters, language and resource policy. Allow explicit per-capability selection, independent sessions, multiple KWS detectors and distinct profiles across clients. No silent substitution; fallback only by explicit policy and report effective selection. Example profiles (unqualified): conventional VAD/SpeexDSP/eSpeak; neural microWakeWord/Silero/JVscribe/Piper; hybrid native speech.device with independent STT/KWS. Example compositions remain unqualified. Vosk is a comparison, not proven low-memory. Profile change validates and admits resources before activation where possible; drain old sessions and reject stale generations; failed transition must have documented recovery, never free in-flight state. Shared immutable models only where backend supports it; mutable state per session.

### Vocal identity and expressive synthesis (refinement of VO2, VO3 and TB5, 2026-12-13)

Owner refinement; no new milestone and nothing implemented by it. Modern synthesis models such as Qwen3-TTS separate the model from the voice it speaks with. The descriptors, profiles and capability queries already planned cover that separation, so an application such as KITTY can replace the model or change the voice without source changes:

- **Vocal identity independent of the model** where the model supports it: a voice is its own selectable item, bound to the models that can render it, not a property of one model.
- **Predefined voices and speaker identifiers**, listed by the voice manifests (TB5) with language, rights and the models they apply to.
- **Voice cloning from reference recordings**, only with the speaker's consent and recorded rights (TTS architecture: consent and voice rights before any cloning research); references stay local, are never sent anywhere by default, and are never persisted implicitly.
- **Reusable voice embeddings** as artifacts with their own identity, digest, origin, consent record and the model family and version they are compatible with; an embedding is rejected, not silently converted, for an incompatible model.
- **Expressive control** (emotion, intonation, style, rate, pitch) as negotiated optional parameters, reported only when the selected model supports them; unsupported requests fail explicitly or are reported as ignored by policy, never guessed.
- **Discovery and negotiation** through the capability descriptors of VO2 and the profiles of VO3: which voices, cloning, embeddings and controls a model offers, and the effective selection reported back.
- **ModelHub** (ADR 0002, MM7) may later manage voice models, predefined voices, embeddings and reference sets as artifacts with versions and rights; the voice layer receives immutable references and decides compatibility and admission, as inference.library does for models.

These enrich the existing contracts and keep them modular: the voice consumer layer owns voice selection and expressive parameters, inference.library runs whatever model renders them, and ModelHub knows what exists.

The [model training, adaptation and personalization strategy](model-training.md#3-voice--concrete-use-cases) distinguishes W7 phrase enrollment or neural KWS training, TB5 speaker selection/reference-conditioned voice cloning and offline synthesis fine-tuning. Reuse the existing W7/TB5/VO2/VO3/VO5 gates, explicit consent, local defaults and qualified adapters. No training engine or additional Voice Express deliverable is required by this deferred research.

### Streaming speech policy (refinement of TB4 and TB5, 2026-12-13)

Owner direction during the first TB4 increment. TB4 delivers generated text to speech as it arrives. Two components stay separate and reusable:

- **Linguistic segmentation** (TB5 boundary, `apps/voice-segmenter.c`) decides only where text may be cut without hurting prosody or intelligibility: sentence ends first, then clause marks once a segment is long, never inside a template marker or past the reply's first line. It knows nothing of the language model, the synthesizer or the audio device.
- **Buffering and playback** (TB4, `apps/voice-playback.c`) decides only when queued audio starts. It holds the first audio until a lead, measured in seconds of audio, is queued or the producer has finished. Chunks play back to back with AHI double buffering. An underrun restarts the display timeline. Stop aborts the active write and drops the queue.

The streaming policy stays configurable (including off, `VoiceStreaming 0`): its benefit depends on the models, backends and resources. The first matrix (2026-12-13) measured that synthesis during generation slows generation by 1.5–2.5 s through the shared backend lock, which bounds the net gain on hosted x86_64. Every threshold is an experimental parameter, not an architectural limit: the minimum length of the first segment, the length after which a clause mark may cut, and the playback lead. All three can be set from the environment for measurement. Nothing in the policy depends on a particular model or backend.

Not implemented in this increment and kept as possibilities, to be qualified with measurements before adoption:

- **Adaptive lead:** derive it from the measured speeds. If the producer makes audio of duration D in time P, and text arrives at rate R, a lead L avoids underruns while L ≥ P − D for the next segment. Estimate P per backend and per guest from recent segments instead of using a constant.
- **Adaptive segmentation:** choose the first-segment length from the same speeds, so that the first chunk is long enough to cover the production of the second.
- **Duration estimates before synthesis:** estimate segment duration from phoneme counts or speaking rate to decide earlier, and correct the estimate with the measured duration.
- **Progressive adjustment from underruns:** increase the lead after an observed underrun and decay it slowly over gap-free turns, bounded so that the first audio never waits for the whole reply unless the producer is slower than real time.
- **Queue occupancy in time:** expose the queued duration (already used for the lead) as the input of the adaptive policy and as a trace for evaluation.
- **Model-side streaming:** synthesizers that stream audio within a segment, and streaming STT (S4), fit the same queue; the segmenter then becomes a prosody hint rather than a hard cut.

External references (NeMo, LiveKit `SentenceStreamPacer`, Pipecat, Hugging Face speech-to-speech, NetEq, VoxServe, LocalAI, Qwen3-TTS, vLLM-Omni), as verified, and their applicability are in [the streaming speech references](../AI_context/research/2026-12-13-streaming-speech-references.md). The most transferable is pacing the synthesizer's text feed by the audio remaining in the queue. Deadline-aware scheduling in the library is cross-project research (aros-sapience pipeline coordination), to be preceded by measuring contention.

Qualification compares short, medium and long replies, measuring separately the time to first audio, the continuity of playback (chunks, underruns, gap time) and the total reply duration. Gains are not required on every short reply. The rule is no unnecessary regression on short replies and a benefit on long ones, with natural speech.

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
