# TTS development roadmap — proposal

VO7 qualifies the prephonemized neural replay of Piper Faber pt-BR through the optional `tts` profile of inference.library on hosted x86_64. Three phrases matched Linux sample counts at 22,050 Hz, with dynamic duration, exact native repeatability and safe short-buffer rejection. A second increment qualifies native UTF-8 phonemization and joined PCM through the same backend. Playback integration, long-text segmentation and the parallel conventional and speech.device tracks remain open. [Piper Faber evidence](../AI_context/research/2026-12-11-piper-faber-inference-library.md) · [Native text evidence](../AI_context/research/2026-12-11-piper-native-text.md)

2026-12-09. Independent A and B tracks; no stage in one blocks the other. The owner authorized the neural VO7 increment under ISSUE-0022.

| Stage | Deliverable / exit gate |
|---|---|
| TA0 | Pin native source, audit build availability, API, language, rights, ownership and existing tests |
| TA1 | Native CLI/client query and speak using supported narrator voice; matching SDK/image, malformed UTF-8, unsupported tags and language |
| TA2 | Async playback, cancel/abort/reply, repeated open/close, concurrent clients, measure resources and first audio |
| TA3 | Optional Pestinha/agents consumer and SPEAK: comparison; no dependency on B |
| TA4 | Document supported platforms, limitations and regression suite; optional upstream proposals separately approved |
| TB0 | Pin conventional and neural candidate sources/models/voice licenses, actual ncnn operators and tensor contract |
| TB1 | Host conventional baseline (Flite or eSpeak NG subject to rights) and independent Piper reference; pt-BR corpus, phoneme and waveform fixtures, dynamic shape/operator audit |
| TB2 | Native conventional PCM/WAV CLI, independent of speech.device and inference.library; native lifecycle and resource evidence |
| TB3 | Native neural PCM/WAV CLI through existing inference.library if feasible; fixed seed where supported, token/shape/PCM parity and bounded output; stop for approval if new ABI/backend needed |
| TB4 | Bounded chunk delivery and AHI playback; cancel, slow sink, underrun, device loss and repeated close; no claim of true model streaming; segmentation and buffering kept separate, thresholds experimental, adaptive policy recorded ([streaming policy](voice-roadmap.md#streaming-speech-policy-refinement-of-tb4-and-tb5-2026-12-13)) |
| TB5 | Voice manifests, language and capability query, multi-voice, pt-BR normalization, long text segmentation; vocal identity separate from the model, speaker IDs, consented cloning, compatible embeddings and expressive controls as negotiated capabilities ([refinement](voice-roadmap.md#vocal-identity-and-expressive-synthesis-refinement-of-vo2-vo3-and-tb5-2026-12-13)) |
| TB6 | Experimental consumer API, optional Pestinha/agents, file export, timing/visemes where supported |
| TB7 | Coexistence with KWS/SNN/generation, playback gating, optional barge-in research; measure contention early in TB3 |
| TB8 | Soak, reproducibility, rights, distribution, documented support; packaging/ABI review after evidence |
| TX | Optional interoperability experiment only after independent contracts; not required for acceptance |

TA and TB may run concurrently; TB2 and TB3 may proceed independently after TB1 evidence. First useful native existing TTS TA1; first independent TTS TB2; first independent neural TTS TB3. TB4 is first independent live playback. No requirement to implement every candidate. Prefer Piper as first neural conversion investigation, Kokoro/Kitten comparison only after artifact audit; selection provisional.

Metrics: first PCM and first audible latency separately, RTF=synthesis seconds/audio seconds, CPU, peak/steady RAM, stack, underruns, cancellation-to-silence and quiescence, pronunciation/intelligibility on held-out pt-BR and English, long text, numerals/dates/acronyms, sample rate/format, repeated lifecycle. Freeze numeric budgets after baseline before final held-out evaluation. Compare naturalness via listening tests, not waveform equality across different engines. No physical m68k/SMP or independent SDK claims.

## Owner clarification — interoperability priority

Interoperability is architecturally optional but a highly desirable strategic objective, not a low-priority nice-to-have. Preserve independent acceptance and execution of both tracks. Investigate the speech.device extension contract early in TA0/TB0 and preserve a feasible adapter boundary during TB design; TX remains a distinct, explicitly pursued integration milestone, conditional on technical feasibility and upstream agreement. Prefer exposing our engines through native speech.device/SPEAK: where feasible while retaining independent PCM/file and advanced controls. No mandatory merger, upstream change, or dependency on successful TX; document blockers and alternatives if integration proves infeasible.
