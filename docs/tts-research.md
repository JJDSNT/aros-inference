# Text-to-speech research — parallel tracks

2026-12-09. Owner direction: investigate existing AROS TTS and develop our own TTS infrastructure as parallel, complementary, non-exclusive tracks. Neither is a prerequisite for, replacement for, or reason to abandon the other. Research registration only; no implementation authorization, new repository, ABI decision or change to E6/Pestinha priorities.

## Track A — existing native AROS speech infrastructure

Investigate the reported speech.device / speechcore implementation and narrator-ts lineage. Audit pinned upstream sources, API/ABI, supported languages, text normalization, pronunciation dictionaries, voice controls, asynchronous I/O, cancellation, PCM output versus direct playback, AHI integration, resource costs and licenses. Establish actual native availability and test independent clients. Preserve compatibility and consider upstream contributions only with separate approval. Reported features from preliminary discussion (UTF-8, numbers, dates, abbreviations) are leads, not verified source findings.

Related references: [Flite.device for AmigaOS](https://www.a500.org/main-menu/projects/flite-device.xhtml), [narrator.wyoming](https://github.com/sidick/narrator.wyoming) and historical narrator.device timing/mouth-shape interfaces. Do not assume compatibility with current AROS speech.device.

## Track B — independent TTS implementation

Design our own native synthesis infrastructure, independent of speech.device availability and evolution. Prefer native C orchestration and existing inference.library model/session/request contracts for neural execution when supported. Conventional engines may run without inference.library. Do not require agents or MCP. Investigate separate linguistic frontend (normalization, language, phonemization, prosody), model-specific synthesis adapters, bounded PCM output, optional AHI playback and cancellation/drain. Frontends may differ by model; do not impose universal phoneme representation prematurely.

| Candidate | Research role |
|---|---|
| [eSpeak NG](https://github.com/espeak-ng/espeak-ng) | Lightweight formant synthesis and phonemization, Portuguese candidate |
| [Flite](https://github.com/festvox/flite) | Compact native C conventional baseline |
| [RHVoice](https://github.com/RHVoice/RHVoice) | Statistical/parametric synthesis, language and voice audit |
| [Piper](https://github.com/OHF-Voice/piper1-gpl) | Neural VITS, Brazilian Portuguese voices, ONNX conversion candidate |
| [Kokoro](https://huggingface.co/hexgrad/Kokoro-82M) | Multilingual neural quality comparison, Portuguese candidate |
| [KittenTTS](https://github.com/KittenML/KittenTTS) | Compact neural model comparison; language coverage to verify |
| [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) | Multi-model runtime/reference and independent validation |
| [SAM](https://github.com/s-macke/SAM) | Historical lightweight reference; rights audit required |

These are preliminary research leads, not selected dependencies. Pin source and artifact versions, audit engine/frontend/model/voice/dataset licenses separately, verify redistribution and commercial-use terms. Do not assume ONNX implies compatibility with the reduced ncnn backend. Investigate dynamic shapes, duration prediction, stochastic inputs, vocoder operators, memory and incremental output; distinguish sentence/chunk synthesis from genuinely streaming model execution.

## Optional interoperability

After independent evidence from both tracks, evaluate a speech.device adapter to our engines, a client adapter to existing speech.device, or coexistence without adapters. No mandatory merger, replacement, upstream modification or shared ABI. Packaging (library, device, service or application-local component) remains undecided. Keep neural execution in inference.library, linguistic policy and playback outside it. A remote synthesis adapter (e.g. Wyoming) is optional and must have explicit network/privacy policy; not a local delivery prerequisite.

## Qualification and voice ecosystem

For each track measure intelligibility and pronunciation (especially pt-BR), first-audio latency, real-time factor, peak/steady RAM, CPU, stack, PCM format and continuity, cancellation and resource recovery. Test concurrent SNN/generation, bounded buffering, slow playback, device loss and repeated lifecycle. Use pinned host references and matching hosted x86_64 AROS SDK/image before native claims. No physical m68k or SMP qualification implied.

Pestinha and conventional applications are potential consumers. Investigate voice identity, rate/pitch, supported emotional controls, word/phoneme timing and lip-sync without promising unsupported features. Coordinate with [wake-word architecture](wake-word-architecture.md) and [roadmap](wake-word-roadmap.md) for playback gating, echo mitigation and optional barge-in. KWS/VAD/STT/TTS remain independently usable. No automatic authorization by voice.

Next research: pinned native speech source audit and independent engine/model audit in parallel; then separate acceptance criteria and roadmap proposals for both tracks. No source audit, conversion, native tests or code import performed in this registration.

## Second research increment

Pinned AROS [README](https://github.com/aros-development-team/AROS/blob/3e85142c241398c24dcd8c942ed7323d926b83e1/workbench/devs/speech/README.md), [header](https://github.com/aros-development-team/AROS/blob/3e85142c241398c24dcd8c942ed7323d926b83e1/compiler/include/devices/speech.h), [implementation](https://github.com/aros-development-team/AROS/blob/3e85142c241398c24dcd8c942ed7323d926b83e1/workbench/devs/speech/speech.c) and [SPEAK handler](https://github.com/aros-development-team/AROS/blob/3e85142c241398c24dcd8c942ed7323d926b83e1/workbench/fs/speak/README.md) inspected (implementation selected lines only). v1 exposes query/write, engine/voice/style/language/rate/pitch/volume/frequency tags; static narrator-only catalog en-US, audio.device playback. Normalization folds Unicode to translator repertoire; UTF-8 is not multilingual synthesis. No public PCM or dynamic registration in header. Native runtime untested. Sherpa [C API](https://k2-fsa.github.io/sherpa/onnx/c-api/html/c-api_8h.html) and [model docs](https://k2-fsa.github.io/sherpa/onnx/c-api/html/tts.html) inspected: model-specific configs, borrowed incremental samples, cancellation and explicit destruction. No model graph conversion or license audit completed. See [architecture](tts-architecture.md) and [roadmap](tts-roadmap.md).

## Owner clarification — interoperability priority

Interoperability is architecturally optional but a highly desirable strategic objective, not a low-priority nice-to-have. Preserve independent acceptance and execution of both tracks. Investigate the speech.device extension contract early in TA0/TB0 and preserve a feasible adapter boundary during TB design; TX remains a distinct, explicitly pursued integration milestone, conditional on technical feasibility and upstream agreement. Prefer exposing our engines through native speech.device/SPEAK: where feasible while retaining independent PCM/file and advanced controls. No mandatory merger, upstream change, or dependency on successful TX; document blockers and alternatives if integration proves infeasible.
