# Integrated AROS voice architecture

2026-12-09. Consolidates [KWS](wake-word-architecture.md), [STT](stt-architecture.md), [TTS](tts-architecture.md) and [DSP](voice-dsp-research.md). Independent capabilities. Implementation is authorized under the [integrated roadmap](voice-roadmap.md), with internal C contracts first and packaging subject to evidence.

## Formalized native voice module

Owner direction (2026-12-16): formalize the modularity already implemented
and make the voice capability boundary an explicit architectural contract
of the native KITTY Express. This is not a new voice engine, a rewrite of
existing modules, a declaration of ABI stability or new implementation
authorization. Preserve the existing J0 priority and qualify only the
remaining gaps after baseline reconciliation.

```text
KITTY -> Agents native APIs -> inference.library (cognition)
      -> native voice module -> inference.library (neural voice providers)
                             -> AHI / native and conventional voice providers
KITT <- playback envelope and presentation state only
```

**Ownership and dependency direction.**
- Inference is the generic model execution authority: backend discovery,
  Model/Session/Request, typed tensors, generation, admission and resource
  lifetime. It must not depend on voice or Agents.
- The native voice module owns capture and playback routing, bounded
  audio streams/format and timing, KWS/VAD, STT/TTS orchestration, selectable
  provider/voice profiles, segmentation, interruption, drain and correlated
  results. Neural adapters use inference.library; conventional providers
  may operate without inference. Do not duplicate model execution,
  scheduling, audio device ownership or global authorization.
- Agents owns agent identity, cognitive execution, runs and mediated
  authorization. It has no mandatory voice dependency and does not own
  microphone or playback. KITTY owns user interaction, conversation policy,
  one authoritative dialogue/history, explicit capture permission and
  coordination of voice and agent lifecycles. KITT remains a presentation
  class. No mandatory network, AG-UI or MCP dependency.
- For the delivered KITTY path, final STT text is submitted exactly once
  to Agents; only the resulting agent text (including bounded incremental
  pieces) is spoken. Voice must never require an implicit direct LLM turn,
  duplicate history or load another GGUF model. Preserve the complete-turn
  standalone Shell/voice-worker client as a compatibility control, not
  as the new agent-backed architecture.

**Reuse the existing implementation.** The current modules provide the
foundation, not evidence of an already public/stable voice service ABI:
- [voice-audio](../apps/voice-audio.h): persistent native audio process,
  private message contract, capture/watch, playback queues, cancel/abort,
  duplex mode, drain and envelopes; does not call inference.library.
- [voice-sessions](../apps/voice-sessions.h): independent STT/TTS slots,
  adaptive residency, `voice_stt_run` (feature file to UTF-8), and
  `voice_tts_render` (phoneme binding to PCM); reuse existing
  feature/phonemizer helpers rather than expose model-specific plumbing
  as the consumer API.
- [voice-wake](../apps/voice-wake.h), [voice-segmenter](../apps/voice-segmenter.h)
  and [voice-playback](../apps/voice-playback.h): reusable wake, text
  segmentation and playback components. Retain provider and licensing
  boundaries (including external replaceable eSpeak NG phonemizer).
- [voice-worker](../apps/voice-worker.h): current application-owned private
  complete-turn protocol couples STT, LLM/history and speech. Refactor or
  compose the existing seams only where required to allow independent
  perception and speech, preserving existing behavior as a control.
  Do not recreate the voice modules or add an unnecessary middleware layer.

**Consumer contract for this Express.** Define and document the native
consumer-facing contract at the application-independent capability boundary:
select a supported source/profile; start/stop capture or wake monitoring;
transcribe an utterance to bounded UTF-8; synthesize supplied text or
incremental pieces into PCM or play them; expose status, playback envelope,
failure, cancellation and quiescence with correlation and explicit buffer
ownership. Use exact formats, lengths, generations and bounded queues.
Distinguish synthesis completion from playback completion; cancel stops
future audio, not already heard speech. Device/mic permission and stream
ownership are explicit. Keep existing implementations and native APIs
below this boundary; select a minimal C/source-object or native IPC seam
after inspecting consumers. No obligation to add new inference.library
vectors, stable public ABI, separate process, repository, or voice.library.
Packaging is a later evidence-based decision, not a prerequisite of KITTY.

**Qualification of the boundary.** Reuse the existing hosted x86_64
STT/TTS, AHI, voice-worker and KITTY controls; demonstrate native
transcribe-only and speak-only (supplied externally generated text)
without loading a language model, then use Agents for cognition and the
same voice module independently in KITTY. Verify provider/profile selection,
explicit unsupported/failure behavior, bounded UTF-8/PCM and byte-order
contracts, cancellation/drain/restart, no stale output, one dialogue and
one GGUF model, shared-library lifetime for independent consumers (ISSUE-0029),
resource admission and measured latency/contended execution. Preserve the
standalone voice consumer without Agents and no-voice Agents regression.
Prove real microphone/playback separately from replay and visual monitor
tests; do not claim acoustic full-duplex or parallel backend execution
without qualified evidence. Earlier evidence, known limitations and
VO0–VO13 remain authoritative; a broader provider/consumer matrix,
multi-client audio arbitration and eventual public library packaging
are future work unless an actual product gap requires them.

See [full-duplex implementation and actual headset findings](../AI_context/research/2026-12-13-full-duplex-design.md),
[voice residency and measured results](../AI_context/research/2026-12-13-conversation-latency.md),
and [joint Express](https://github.com/JJDSNT/aros-sapience/blob/main/docs/kitty-express-joint-roadmap.md).
The new formal boundary is a direction for the implementation and
qualification review, not evidence that all of these contracts exist today.

## Reference composition and voice-worker boundary

Owner clarification (2026-12-16): distinguish the **generic voice module**
from the **application-owned conversational voice-worker**. The latter,
currently in this repository, is a reference composition prototype used by
the Shell and KITTY, not the voice service itself. Evolve the KITTY
worker/controller as the reference implementation of how independent
voice and Agents capabilities cooperate, rather than turn the entire
conversational worker into a generic voice library.

| Boundary | Owns | Does not own |
|---|---|---|
| Generic voice module | Capture/playback, KWS/VAD/STT/TTS, profiles, PCM and timing, audio device ownership, voice request lifecycle | Agent execution, conversation history, tool authorization or implicit LLM generation |
| Agents | Identity/session/run, cognition and native provider binding, operation events, authority and tools | Capture/playback or microphone policy |
| Inference | Generic model/session/request execution, backend and model resource lifetime | Application dialogue, agent policy, audio orchestration |
| KITTY application worker/controller | Select and coordinate voice and agent sessions, route transcript once, stream agent result to speech, correlate runs/audio/UI events, interaction policy and coordinated cancellation/reset/shutdown | Direct LLM generation for the agent-backed dialogue, duplicate model/history, independent tool authorization, low-level STT/TTS/audio implementation |
| KITTY UI / KITT | Interaction, visible state and transcript; KITT presents playback envelope | Model execution, audio ownership or blocking runtime work |

The reference worker may retain bounded presentation/prompt policy and
one logical conversation state through the native Agents contract;
avoid independent divergent conversational histories. In the agent-backed
path, its direct model generation and complete-turn speech coupling are
replaced with composition of existing native APIs: voice produces
transcript; Agents performs the cognitive run; voice speaks the result.
Stop coordinates cancellation and quiescence of both providers, rejects
stale output using correlated generations, and returns truthful terminal
state. No new global daemon, mandatory voice library, or network protocol.
Keep the current standalone complete-turn Shell path as a regression
control, with direct inference cognition only in the non-agent path.
Choose reuse/refactor/placement based on source and consumer evidence;
no repository move, new public ABI or implementation start implied.
This makes the worker a reference composition pattern for future native
applications, but does not require other applications to use it.

## Data plane
AHI capture adapter -> bounded PCM blocks with format, stream generation, sample index and clock metadata -> optional AEC (paired render reference) -> optional noise suppression/gain -> fan-out to KWS/VAD/STT with model-specific resampling/features. File/replay sources independent. TTS conventional or neural -> bounded PCM sink (file/application or AHI playback); render reference from actual submitted playback after applicable mixing/gain/resampling, with timing and discontinuity metadata. Submitted audio is not necessarily audible audio: track completion/delay and qualify hardware clocks. Native speech.device track remains independent, currently audio.device playback; reference access not established. Without reference use explicit playback gating or half duplex, never claim system-wide AEC. Other applications' audio may be unavailable. No mandatory global mixer or daemon.

## Ownership
Initially shared internal C audio contracts and adapters, not a new public library. One owner per configured capture source where supported, independent bounded subscriber queues and explicit gaps, no allocation/blocking/inference in callback. Owner task controls lifecycle, quiescence before freeing, fair bounded work, no SMP assumptions. DSP state per stream, model state per detector/session, no shared mutable state across clients. Reuse features only identical manifests. Separate DSP deadline from serialized neural execution gate; measure contention before scheduling/backend changes. 16 kHz mono PCM16 20 ms=640 B; 500 ms=16 KB per queue, not total memory. AEC may require different rate/frame size; resample at explicit boundaries, preserve clock mapping. No universal frame size.

## Control plane
Opt-in mic, visible listening, mute stops capture and clears pre-roll, no persistence/network by default. Idle -> listening -> wake or push-to-talk -> utterance -> final transcript -> optional agent decision -> TTS -> listening. VAD alone not authorization. Partial transcripts not irreversible commands. During playback, default gate wake decisions; qualified AEC and barge-in opt-in permit listening, VAD candidate interruption then policy cancels TTS and drains sink; retain generation tags to reject stale outputs. Do not equate VAD with speaker verification. TTS completion and playback completion distinct. Conventional apps may use any capability without agents/MCP; agents orchestrate, MCP optional tools. Native speech.device interoperability highly desirable, not acceptance dependency.

## Dependency map
W0/S0/TA0/TB0/V0/A0 share source/driver audits; W1/W2, S1/S2, TA1, TB1–TB3, V1/V2 and A1/A2 can progress on replay independently. Live W3/S5/V3/A3 share qualified capture contract; TB4 supplies own render reference, A3 also requires verified duplex and alignment. A4 needs VAD, playback cancellation and qualified AEC; STT optional for interruption confirmation. W4 service and S7/TB6 consumer APIs can remain separate until shared owner need proven. TX desirable and pursued independently; no assumption speech.device provides PCM reference. Integrated qualification I0 common contracts and replay fixtures; I1 shared capture and bounded fan-out; I2 half-duplex conversation; I3 qualified full-duplex/barge-in; I4 contention, fault injection, soak and rights/packaging review. Each I gate conditional on relevant component evidence, not all component milestones. The current replay evidence and qualification limits are tracked in [ISSUE-0022](../AI_context/issues/ISSUE-0022.md).

## Model-selectable capability composition

The [integrated VO0–VO13 roadmap](voice-roadmap.md) consolidates the detailed milestones and defines capability descriptors, adapter compatibility and declarative Voice Profiles. Preserve inference.library Model/Session/Request as the neural execution authority; voice descriptors add semantic metadata and do not duplicate model loading or scheduling. Conventional and native engines remain independently selectable. Explicit selection, no silent fallback, per-session mutable state, bounded admission and quiescent profile transitions are required. The VO roadmap refines the earlier I0–I4 integration sketch and governs the authorized voice work.

See [voice and agents cooperation](voice-agents-integration.md) for VO12/VO13 native perception/action adapter, D2/D3 lifecycle and authority, model selection and coexistence evidence. No new milestone or dependency.
