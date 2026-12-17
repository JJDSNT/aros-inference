# Integrated AROS voice architecture

2026-12-09. Consolidates [KWS](wake-word-architecture.md), [STT](stt-architecture.md), [TTS](tts-architecture.md) and [DSP](voice-dsp-research.md). Independent capabilities. Implementation is authorized under the [integrated roadmap](voice-roadmap.md), with internal C contracts first and packaging subject to evidence.

## Formalized native voice module

Owner direction (2026-12-16): formalize the modularity already implemented
and make the voice capability boundary an explicit architectural contract
of the native KITTY Express. This is not a new voice engine, a rewrite of
existing modules, a declaration of ABI stability or new implementation
authorization. Preserve the existing J0 priority and qualify only the
remaining gaps after baseline reconciliation.

Under [Sapience Voice Express](https://github.com/JJDSNT/aros-sapience/blob/main/docs/voice-express-roadmap.md), the independent voice module is reused through an optional native Agents conversational capability. This refines the earlier approach in which KITTY coordinated both providers separately; the existing implementation/evidence remains a standalone reference.

```text
KITTY -> Agents (optional reusable conversation)
          -> cognitive provider -> inference.library
          -> native voice provider -> Voice module -> AHI / conventional providers
                                                    -> inference.library
Other native applications may use Voice or Inference independently.
KITT <- correlated own-voice playback envelope and presentation state only
```

**Ownership and dependency direction.**

- Inference is the generic model execution authority: backend discovery,
  Model/Session/Request, typed tensors, generation, admission and resource
  lifetime. It must not depend on voice or Agents.
- Voice owns acoustic capture/playback, bounded audio streams/format and
  timing, KWS/VAD, STT/TTS, selectable profiles, segmentation, interruption,
  drain and correlated results. Neural adapters use inference.library;
  conventional providers may operate without it. Do not duplicate model
  execution, scheduling or audio device ownership.
- Agents owns identity, native sessions/runs, cognitive execution and
  mediated authorization. Its optional conversational component owns
  generic bounded semantic history/turn policy, voice-provider binding
  and coordinated cancellation across modalities. No mandatory voice
  dependency or audio-device runtime in the core. Voice reports playback
  extent; Agents owns the history policy. Wake/VAD never grants authority.
- KITTY owns user interaction, preferences, explicit capture permission
  and product presentation, not independent dialogue coordination. KITT
  remains a presentation class. No mandatory network, AG-UI or MCP.
- Final STT text is submitted once to cognition; only approved response
  text is rendered. Voice never requires an implicit direct LLM turn,
  duplicate history or a second GGUF. Preserve the standalone complete-turn
  Shell client as a regression control.

**Reuse the existing implementation.** The modules are a foundation, not
evidence of a stable consumer ABI:

- [voice-audio](../apps/voice-audio.h): persistent native audio process,
  private message contract, capture/watch, playback queues, cancel/abort,
  duplex, drain and envelopes; no inference calls in the audio process.
- [voice-sessions](../apps/voice-sessions.h): independent STT/TTS slots,
  adaptive residency, feature-to-UTF-8 and phoneme-to-PCM; reuse helpers
  behind native consumer contracts rather than expose model plumbing.
- [voice-wake](../apps/voice-wake.h), [voice-segmenter](../apps/voice-segmenter.h)
  and [voice-playback](../apps/voice-playback.h): reusable wake, segmentation
  and playback. Retain provider/licensing boundaries including eSpeak NG.
- [voice-worker](../apps/voice-worker.h): current private full-turn protocol
  combines STT, LLM/history and speech. Use its evidence to extract or
  compose existing perception/speech seams and move reusable semantic
  orchestration to Agents; do not recreate voice modules.

**Consumer contract and qualification.** Select supported source/profile,
start/stop capture or wake; independently transcribe to bounded UTF-8,
synthesize supplied text or incremental pieces into PCM or play them;
expose playback envelope, status, failure, cancellation, drain and
quiescence. Use exact formats, lengths, generations, bounds and explicit
ownership. Synthesis completion differs from playback completion; cancel
stops future audio, not sound already played. Device/mic permission is
explicit. Choose minimal C/source-object or IPC seam from evidence; no
mandatory new library, process, public ABI or vector expansion.

VE1–VE2 demonstrate native transcribe-only/speak-only without a language
model; VE3 matches SDK; VE4–VE5 build optional Agents provider/conversation;
VE6 proves KITTY consumption and VE7 qualifies VO13. Preserve prior hosted
x86_64 STT/TTS/AHI, voice-worker and KITTY controls; verify explicit
unsupported/failure paths, UTF-8/PCM and endian contracts, resource admission,
shared lifetime (ISSUE-0029), cancellation/drain/restart, slow clients,
one dialogue/model and measured latency/contended execution. Live acoustic
full duplex needs qualified render reference/AEC and separate evidence.
Earlier VO0–VO13 and limitations remain authoritative.

## Reference composition and voice-worker boundary

The existing standalone voice-worker is a reference composition prototype,
not the generic voice provider. Its application-owned pipeline established
useful turn, residency, streaming, and interruption behaviour. Reuse
these mechanisms; separate semantic history/prompt and turn coordination
into the optional Agents conversational component and expose acoustic
stages through the Voice provider. **KITTY is the reference consumer**
of the latter Agents capability, not the owner of the reusable pipeline.
The previous application-owned composition is preserved in Git history
and as the standalone Shell/KITTY v0 regression baseline. Do not force
Agents onto independent voice clients or turn the monolithic worker into
a generic library.

No new daemon, physical module, repository or public ABI is mandated.
Keep native owner-task/message boundaries, one logical history, bounded
queues, generation correlation and verified quiescence; PCM stays in
specialized tasks. Separate an interruption of playback from cancellation
of cognitive or authorized tool work. Reuse VO12/VO13 and SE1 without
reopening accepted increments absent a concrete integration defect.

See [voice/Agents cooperation](voice-agents-integration.md),
[full-duplex evidence](../AI_context/research/2026-12-13-full-duplex-design.md)
and [latency evidence](../AI_context/research/2026-12-13-conversation-latency.md).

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
