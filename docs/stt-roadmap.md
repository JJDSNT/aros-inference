# STT roadmap — proposal

S2 backend checkpoint. The CPU-only ORT Basic minimal build passed dynamic INT64 on Linux and cross-configures with the hosted x86_64 SDK. The next native gate is the environment layer and a linked dynamic INT64 control graph, followed by the JVscribe operator set. [ORT feasibility](../AI_context/research/2026-12-10-ort-aros-feasibility.md)

Integrated voice authorization applies. S2 now has native PCM feature replay, with full native graph execution and inference.library integration pending. [JVscribe evidence](../AI_context/research/2026-12-09-jvscribe-native.md)

2026-12-09. Supersedes the preliminary S0-S6 research sketch. Work follows the integrated voice authorization.

| Stage | Gate |
|---|---|
| S0 | Pin source, artifacts, corpus and rights; audit native AROS STT, AHI capture and reduced ncnn operator/tensor contracts |
| S1 | Host English streaming sherpa-ncnn control, JVscribe pt-BR CTC feasibility, Whisper multilingual quality baseline; freeze held-out corpus and budgets |
| S2 | Native PCM replay CLI with first compatible model via existing inference.library; feature/token/state parity, bounds, cancellation and contention probe |
| S3 | Portuguese CTC native qualification; FP32 first, INT8 only after evidence; compare same corpus against Whisper and Vosk; no causal claim without state audit |
| S4 | True streaming native replay with partial/final events and explicit chunk/cache state; English control acceptable, Portuguese streaming separately qualified |
| S5 | Live AHI capture, push-to-talk, optional VAD endpointing, gaps/mute/device loss and quiescence |
| S6 | Long-file/segmented transcription, bounded memory, timestamp/overlap handling |
| S7 | Experimental consumer API, optional KWS/Pestinha/agents, TTS coexistence and playback gating |
| S8 | Soak, rights, packaging, regression and supported-platform documentation; optional native interoperability |

S3 and S4 independent after S2; S6 independent of live capture. S5 requires qualified capture and appropriate recognition mode; S7 integration only after relevant gates. First native recognition S2, first Portuguese S3, first causal streaming S4. Portuguese causal streaming not guaranteed by S3. If ncnn contract fails, document and seek approval before new backend/ABI. Metrics WER/CER same normalization/corpus, command exact match, silence false transcripts, first partial/final/endpoint latency, RTF (compute/audio), peak/steady RAM, CPU, stack, queue/gaps, cancellation/quiescence. Held-out accents/noise, long utterances, numerals and silence. Hosted x86_64 matching SDK/image first; physical m68k/SMP not qualified. See the S2 evidence above for executed controls.
