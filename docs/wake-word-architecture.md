# AROS wake-word architecture — proposed design

2026-12-09. Research proposal, not accepted ABI or implementation authorization. Companion to [wake-word research](wake-word-research.md). E6 remains paused; Pestinha remains priority.

## Architecture and packaging

Prefer a standalone native C owner task (working name wakewordd), initially a CLI replay harness with the same internal engine. A small client library may later wrap a versioned local Exec message protocol if multiple consumers justify it. Do not put capture, registration or activation policy in inference.library. No new repository yet. No mandatory agents/MCP dependency. AHI adapter is optional for replay. General shared audio service is a future option, not a prerequisite.

Capture adapter -> bounded PCM queue -> normalization/resampling -> model-specific feature frontend -> detector adapter -> decision policy -> registration/event broker. Optional VAD gates decisions, not necessarily feature/state updates. Optional post-wake STT consumes a bounded pre-roll and live stream only with explicit consent. Keep STT/TTS and agent actions outside detector. One capture owner per configured source; no claim of global exclusive microphone access or AHI multiplexing.

## Evidence and limits

[ESPHome component documentation](https://esphome.io/components/micro_wake_word/) demonstrates multiple models, per-model thresholds, optional VAD, configurable ring duration and model manifests. [Source](https://api-docs.esphome.io/micro__wake__word_8cpp_source) shows producer-only ring writes and consumer-owned reset on overflow. [Header](https://api-docs.esphome.io/micro__wake__word_8h_source) separates inference task and detection queue. These are unpinned source observations, not AROS tests. [AROS AHI autodocs](https://developers.aros.org/fr/documentation/autodocs/ahi_device.html) surfaced but full recording entries could not be retrieved in this round. Audit pinned AROS source for record hook, sample type, buffer lifetime, record capability, stop synchronization and hosted/physical driver support before capture implementation.

## Native ownership and timing

Owner task uses Wait on control port, capture notification, inference completion and timer; bounded work per turn with fairness. Capture callback may be interrupt context: no allocation, blocking, inference or arbitrary application callback. Copy borrowed samples into preallocated bounded storage only using a verified interrupt-safe mechanism; signal owner. Validate producer/consumer synchronization for actual platform; do not assume SMP safety. Stop capture and establish callback quiescence before freeing storage. Replay uses identical chunk contract.

PCM chunks carry source generation, monotonic sample index, format and discontinuity indication. Internal candidate 16 kHz mono signed 16-bit PCM, but frontend rate is manifest-specific. Example 20 ms = 640 bytes, 500 ms queue = 16,000 bytes, 1 s pre-roll = 32,000 bytes, distinct buffers; 48,000 bytes total excluding features, model, requests and stacks. These are illustrative budgets, not measured requirements. Capture queue absorbs scheduling jitter; analysis window and pre-roll are separate. Overflow rejects whole chunks, increments counter, invalidates stream generation, resets resampler/frontend/model/policy and suppresses detection until warm-up. Never splice gaps as continuous speech.

Detector adapter has prepare, submit/step, completion, reset, close semantics; immutable model shared only if backend supports it, per-stream mutable state isolated. Fixed-window DS-CNN via existing ncnn FP32 first; streaming microWakeWord comparison; native C MFCC/DTW baseline independent of inference.library. Model manifest specifies version, digest, license, phrase/language, input rate/layout, feature algorithm/version, normalization, window/hop, output interpretation, state/reset, thresholds, resource limits. Reject unsupported or malformed manifests before activation. Share features only for identical frontend configuration. No arbitrary executable model plugins in first prototype.

Use existing async Request contract, at most one outstanding request per detector initially, bounded total admission; do not block capture. Fixed-window stale requests may be skipped; streaming state must reset on missed required steps. Tag requests with generation and sample interval; discard stale results but acknowledge and release them after quiescence. Existing serialized inference gate can starve continuous KWS under generation/SNN; measure queue delay and missed deadlines before choosing dedicated backend, scheduling changes or parallelism. No real-time promise.

## Control and event contract (conceptual, not ABI)

Operations: query capabilities/status, register approved model/phrase, enable/disable registration, subscribe/unsubscribe, poll/take event, acknowledge, mute/unmute, close. Separate model catalog from subscriptions; same model may serve multiple subscribers. Opaque registration IDs plus generation, bounded quotas, explicit owner and duplicate-phrase policy. Default same phrase fan-out only to opted-in subscribers; exclusive command routing is separate policy. Service is sole authority for microphone enablement; no implicit capture on library open. Use fixed-size versioned messages or bounded copied payloads; no borrowed model/audio pointers in public events. Signal plus bounded per-client mailbox preferred over unbounded PutMsg; any loaned message must be replied before reclamation. Define port lifetime handshake, busy close, abandoned client policy; never free in-flight messages on timeout. AROS shared address space is not a security boundary.

Detection event: version, registration/model ID, stream generation, sequence, sample interval, monotonic timestamp, score with model-specific interpretation, flags. No raw audio by default. Slow subscriber cannot stall capture; bounded queue coalesces or drops with explicit loss counter. Unregister prevents new events and drains/acknowledges outstanding events before final close. Wake event is not authorization or speaker identity.

Lifecycle: STOPPED -> STARTING -> WARMUP -> LISTENING -> COOLDOWN -> LISTENING; MUTE/STOPPING/ERROR from active states. Mute stops capture by default, invalidates pending events, clears audio and drains requests; restart warms up. Device loss and overflow reset generation. Policy uses threshold, consecutive/window score aggregation, optional VAD and cooldown; no universal threshold. Playback gating is initial self-trigger mitigation, echo cancellation later. No persistent raw audio, network or background autostart by default; visible listening state.

## Preliminary qualification sequence (superseded numbering)

The [W0–W9 development roadmap proposal](wake-word-roadmap.md) supersedes the W0–W5 identifiers below; retained for historical context only.

W0 pinned source/model/license audit and host replay with independent reference.
W1 native replay using existing disk-loaded inference.library; feature/logit/decision parity and bounded lifecycle, no AHI prerequisite.
W2 AHI recording probe and continuous capture; verify actual driver capability and stop/overflow behavior.
W3 standalone service with two independent conventional clients, registration, mute, slow subscriber, stale completion, fault injection, repeated close and resource accounting.
W4 coexistence with SNN/generation and optional Pestinha/agents consumer; no MCP requirement.
W5 optional enrollment, VAD/STT handoff and multi-phrase optimization only after evidence.

Measure false accepts/hour, false rejects by speaker/accent/noise, latency p50/p95/p99 from annotated phrase end, capture drops, queue wait, CPU, memory and stack, idle/loaded behavior. Freeze corpus and thresholds before held-out evaluation; set target budgets after baseline and owner review. Hosted x86_64 first, no physical m68k/SMP/independent SDK qualification. No experiments executed in this increment.
