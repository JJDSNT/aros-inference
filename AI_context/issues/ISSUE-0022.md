# ISSUE-0022 — Integrated voice bootstrap

**Active integrator:** native hosted x86_64 Shell voice demonstrator.
The owner authorized a wake-word-activated conversation in Brazilian
Portuguese with VAD, JVscribe, locally generated language-model replies,
Piper, AHI playback, turn history and spoken interruption. The application
uses inference.library and native AROS services directly. Qualify each
coupling with the existing component fixtures, and prioritize native
phonemization of arbitrary model text, multilingual response quality,
memory admission and concurrency where the application needs it.
[Demonstrator acceptance](../../docs/voice-roadmap.md#active-work)

The Shell demonstrator now qualifies a two-turn Portuguese dialogue
with Qwen2.5 0.5B Instruct Q4_K_M in a 768 MiB hosted guest. The
application owns the ChatML template and turn history. The final check
confirmed a greeting, context recall, reset and library expunge. The
initial SmolLM2 and prompt controls remain documented. Broader response
quality, co-resident memory and interactive voice latency remain
open. [Model comparison and native evidence](../research/2026-12-11-ptbr-dialogue-models.md)

The demonstrator has a native UTF-8 to PCM path for Piper Faber pt-BR.
An isolated eSpeak NG process creates sentence bindings, and the existing
ORT backend renders them through the optional TTS profile. Joining this
path to live dialogue and AHI playback remains open. [Native Piper text evidence](../research/2026-12-11-piper-native-text.md)

The combined Qwen and Piper profile passed the two-turn native AHI
monitor control, reset and teardown. One earlier run missed semantic
recall, which remains a Qwen qualification gap.
[Spoken Shell dialogue evidence](../research/2026-12-11-spoken-dialogue.md)

The controlled half-duplex Shell check completed two live AHI turns
with WebRTC endpointing, JVscribe and contextual Qwen replies rendered
by Piper. Independent monitor evidence and lifecycle checks passed.
Recognition errors, semantic recall, continuous interaction and a
physical microphone remain open. [Live dialogue evidence](../research/2026-12-11-dialogue-live-input.md)

VO10 demonstrates concurrent AHI capture and Piper audio playback,
echo suppression and interruption of the active AHI write on the
controlled hosted Pulse monitor route. Echo-only caused no interruption
and JVscribe recognized the distinct near-end speech after barge-in.
Physical acoustic paths, interruption of an active synthesis request,
and conversational continuation after the interruption remain open.
[Duplex viability evidence](../research/2026-12-11-vo10-barge-in.md)

VO9 qualifies one controlled native half-duplex turn. Its remaining
work covers live microphone timing, capture rearm across turns,
open-ended responses using the native phonemizer and endpointer-driven
admission. The qualified VO9 turn provides the baseline for later integration.
[Half-duplex evidence](../research/2026-12-11-half-duplex-ahi-voice.md)

**VO10 authorization.** The owner approved a full-duplex viability
probe with concurrent capture/playback, echo cancellation and barge-in. Earlier milestones remain partially
qualified and their open gates stay recorded in the roadmap. Reopen an
earlier task only when it blocks this turn. The records below preserve
the order and scope of the component evidence.
[VO0–VO8 qualification matrix](../../docs/voice-roadmap.md#qualification-and-open-work-through-vo8)

VO7 qualifies the prephonemized neural replay of Piper Faber pt-BR through the optional `tts` profile of inference.library on hosted x86_64. Three phrases matched Linux sample counts at 22,050 Hz, with dynamic duration, exact native repeatability and safe short-buffer rejection. The native phonemizer increment is recorded above. Playback integration and the parallel conventional and speech.device tracks remain open. [Piper Faber evidence](../research/2026-12-11-piper-faber-inference-library.md)

VO6 qualifies the integrated JVscribe PCM replay on hosted x86_64 with the kernel from AROS PR #2659. The client explicitly selects the optional ORT CPU backend and uses the generic named tensor request. Both locked Brazilian Portuguese samples matched Linux CTC decisions and transcripts. The independent INT64 control passed by file and by buffer. Live capture, streaming, long-file handling and broader quality and resource gates remain open. [Integrated JVscribe evidence](../research/2026-12-11-jvscribe-inference-library.md)

The standalone CPU-only ORT port passed on hosted x86_64 with the central SDK. Both ORT loading paths returned exact dynamic INT64 results for lengths 1 and 5. This qualifies the separate reduced Add profile. [Native evidence](../research/2026-12-10-ort-aros-platform.md#native-cpu-control)

The AROS environment layer compiles with the pinned CPU-only ORT profile. The isolated hosted C++ controls passed using the qualified central toolchain and SDK. The historical toolchain findings are tracked in [ISSUE-0016](ISSUE-0016.md) and [ISSUE-0025](ISSUE-0025.md). [ORT platform work](../research/2026-12-10-ort-aros-platform.md)

ORT adoption starts with a tracked recipe for acquisition, host execution and the AROS cross-build checkpoint. Earlier external-port gaps are tracked separately. [ORT recipe](../../ports/onnxruntime/README.md) · [ISSUE-0024](ISSUE-0024.md)

The ORT feasibility checkpoint confirmed dynamic INT64 in the reduced CPU-only host runtime and native file IO, alignment and monotonic timing. Reduced ORT 1.20.1 cross-configures with local adjustments. AROS environment services and final link remain open. Standalone C++ probes exposed shutdown and exception handling gaps in the same guest. [ORT feasibility](../research/2026-12-10-ort-aros-feasibility.md)

The earlier JVscribe increment established native PCM frontend and Linux graph parity through the bounded tensor binding. Backend contention remains independent. [JVscribe evidence](../research/2026-12-09-jvscribe-native.md)

Exec signaling now wakes idle workers with a timer watchdog for owner abandonment. Hosted lifecycle and paced regression passed. [Dispatch evidence](../research/2026-12-09-worker-dispatch.md)

Hosted contention controls separated idle polling, global backend serialization and generation slice size. No runtime change was selected. Other capabilities remain paused for this increment. [Comparative results](../research/2026-12-09-inference-contention.md)

Live AHI KWS detected both model-specific activations in controlled monitor input, rejecting silence, other speech and the alternate phrase in this run. Gap reset, session isolation and teardown passed. [AHI KWS evidence](../research/2026-12-09-kws-ahi.md)

Live AHI capture now feeds the existing VAD endpoint path. Monitor playback demonstrated onset, a dropped block, renewed onset and endpoint. RDPSource, input failure and replay were exercised separately. [AHI/VAD evidence](../research/2026-12-09-ahi-vad.md)

Status: active. On 2026-12-09 the owner authorized starting VO0–VO13 in this repository, beginning with VO0 and evidence-driven VO1–VO3. This supersedes the voice implementation hold in the research documents. Pestinha remains an independent priority. Other E6 modalities and pending MCP expansion remain paused. Upstream interventions and incompatible inference contracts require review.

[Execution roadmap](../../docs/voice-roadmap.md) · [VO0 audit, experiments and pending work](../research/2026-12-09-voice-vo0.md)

[Native SpeexDSP, host AEC3 and independent capability probes](../research/2026-12-09-voice-aec-replay.md). VO8 stays open and has no dependency edge to independent KWS, VAD, STT or TTS acceptance.

[Native AEC3, coexistence and functional host model evidence](../research/2026-12-09-voice-native-increment.md). Continue dynamic-path and recorded-room AEC qualification separately from the opt-in ncnn graph/buffer experiments. Preserve the validated v4 inference consumer paths.

[First native neural replay and IFG1 evidence](../research/2026-12-09-voice-fixed-graph.md). The owner prioritized generic fixed-shape KWS execution and substitution through inference.library. The scheduling and live KWS gates stay open. Piper, JVscribe and independent half-duplex work proceed in parallel.

[Paced replay, corpus, VAD, native operators and VO8 follow-up](../research/2026-12-09-voice-latency.md). Continue tracing queue dispatch and lock hold before changing scheduling. Qualify KWS with real positive utterances and identify a record-capable AHI configuration. Compare reduced ORT and bounded lowering for full typed neural models. Keep all three AEC engines selectable.

The WSLg ALSA default is now reproducible per process. Linux duplex passed, and source plus runtime evidence identifies a playback-only ALSA AHI mode on the matched AROS build. [Audio route and driver audit](../research/2026-12-09-voice-wslg-ahi.md)

Native VAD replay passed on a Linux duplex recording. AHI driver evolution is tracked independently in [ISSUE-0023](ISSUE-0023.md).

Initial hypothesis: a real host synthesizer can supply two explicitly selected voices to one bounded PCM replay path while a separate native client queries the system synthesizer. Pass criteria are distinct PCM identities, valid frame rates and observed activity, silence/format/selection rejection, independent replay sessions, exact host/guest event parity and a successful native catalog query. Audible output is a separate result.

## Workbench assistant target

The owner selected a native Workbench assistant as the product goal.
The controlled Shell session now rearms without Shell commands and
releases its resources after two successful replies. The next
application gate is controllable session ownership, including stop
during each stage and reset with stale-result rejection. Physical
microphone, Portuguese recognition, conversational role quality and
latency remain separate qualification gaps.
[Workbench roadmap](../../docs/voice-roadmap.md#workbench-assistant)

The Shell session now latches a stop request across stages. Native
controls qualified generation cancel with no stale reply and AHI
playback abort with cleanup. A stop sent to the parent during capture
waited for the helper deadline. Child stop propagation and the
Workbench start/stop/reset control channel remain open.
[Stop controls](../research/2026-12-11-dialogue-live-input.md#session-stop-toward-workbench)

Generation latency now precedes the control port and the GUI. Live
turns took 73 to 89 seconds because the scalar llama.cpp build
replays the full history on every request. A host control measured
about ten times faster prefill with AVX2. The reference image now
carries the merged XSAVE and AHI capture fixes.
[Latency findings and revised order](../research/2026-12-12-dialogue-latency.md)

2026-12-12: VO step 2 of the revised Workbench order is done for the
hosted spoken profile. `C:voice-worker` owns the model, history and
helpers. Clients drive it through a control port, and its events carry
session generations. Stops passed in capture, transcription, generation,
phonemization, synthesis and playback, and so did an idle stop, reset,
release over three lifetimes and restart with an identical reply. The
existing dialogue checks pass through it. Open: inference.library loses
memory per load and expunge on hosted AROS; a crash was seen once in a
client that mixed direct library use with the worker; Piper synthesis
does not check Ctrl-C.
[Worker](../research/2026-12-12-voice-worker.md)
