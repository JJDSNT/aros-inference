# Streaming speech: external references and applicability to TB4

2026-12-13. Research record from the owner's supplementary survey of how conversational AI systems balance time to first audio, linguistic segmentation, playback continuity and compute. Non-normative: no new milestone, no external dependency, no implementation commitment. Each reference was opened on 2026-12-13. Each entry states what the page itself supports; where only part of a long page was read, that is said. Cross-project scheduling and backpressure considerations are in aros-sapience `docs/research/pipeline-coordination.md`.

## References as verified

| Reference | What the page supports | Verdict |
|---|---|---|
| [NVIDIA NeMo Voice Agent, TTS](https://docs.nvidia.com/nemo/labs-voice-agent/about/core-concepts/speech-pipeline/text-to-speech) | Text aggregation is "not part of the TTS service": an `LLMTextProcessor` with `SimpleSegmentedTextAggregator`; `first_segment_words`, `min_sentence_length` (default 5), `extra_separator`. States the failure we measured: a short opening plays out "before Magpie synthesizes the next segment". No buffering parameter documented. | Confirmed, except buffering |
| [RealtimeTTS](https://github.com/KoljaB/RealtimeTTS) | The README shows `feed()`/`play()`, sentence splitting via stream2sentence, and a `--startup-buffer-ms` server flag. The claimed parameters (early fragment, minimum first fragment, minimum sentence length, buffered seconds) are **not on the README**; they may be in the linked API docs, which were not read. | Not verified |
| [LiveKit Agents, TTS](https://docs.livekit.io/reference/python/livekit/agents/tts/index.html) | The class is `SentenceStreamPacer`, not "StreamPacer": `min_remaining_audio` (default 5.0 s) and `max_text_length` (300); it "decides when to flush based on remaining audio duration". Parameter details come from the part of a long page that was only summarized. | Partially verified |
| [Pipecat / Nemotron streaming pipeline](https://github.com/pipecat-ai/nemotron-january-2026/blob/main/docs/streaming-pipeline-architecture.md) | First segment in streaming mode (~370 ms TTFB), later ones in batch mode "for higher quality"; `first_segment_max_tokens` 24, `segment_max_tokens` 32, `segment_hard_max_tokens` 96, `use_adaptive_mode`. | Confirmed |
| [Hugging Face speech-to-speech](https://github.com/huggingface/speech-to-speech) | Interchangeable backends per stage, threads connected by queues, `--playback-buffer-ms` (196 ms in the packaged client), and the packaged client "drops the audio it has queued" on interruption. | Confirmed (packaged client) |
| [WebRTC NetEq](https://webrtc.googlesource.com/src/+/refs/heads/main/modules/audio_coding/neteq/) | Directory listing only: `delay_manager`, `buffer_level_filter`, `underrun_optimizer`, `packet_arrival_history`, `decision_logic`. The principles are inferred from these components, not stated on the page. | Partially verified |
| [VoxServe v2](https://vox-serve.github.io/2026/11/01/voxserve-v2.html) | An urgent lane runs "first chunks, and chunks whose deadline is less than 100 ms away" on the whole GPU at high priority; continuation chunks run in a background lane; prefill can be deferred up to 100 ms. GPU results. | Confirmed |
| [LocalAI realtime](https://localai.io/docs/api/openai-realtime/index.html) | `streaming.clause_chunking` (server-side clause splitting for backends "without native incremental text input") vs a persistent incremental Qwen3-TTS session that "takes precedence". The modes are alternatives, not combined. | Partially verified |
| [Qwen3-TTS Technical Report](https://arxiv.org/abs/2601.15621) | Streaming TTS with a dual-track LM. The 97 ms is the tokenizer's first-packet emission figure in the abstract, not an end-to-end latency. | Confirmed (abstract) |
| [vLLM-Omni TTS serving](https://docs.vllm.ai/projects/vllm-omni/en/stable/user_guide/examples/online_serving/text_to_speech/) | Streamed PCM, a WebSocket with `input.done` (end of text distinct from end of audio), sentence split granularity, batch endpoint, and client prebuffering of 2 chunks in the demo. No scheduler or priority options in the part read. | Partially verified |

## Applicability to our architecture

Our setting differs from most references in two ways:

- **Serialized execution.** inference.library runs every backend call under one lock, so generation and synthesis interleave at slice granularity and never run in parallel. Synthesis during generation slows generation.
- **The audio producer is slower than in GPU systems.** Piper renders a segment in roughly 0.2–1.0 s against 1–5 s of speech, after a 0.4 s phonemizer start.

So the references inform the policy, not the constants.

1. **Segmentation outside the synthesizer** (NeMo, LocalAI clause chunking). This matches the separation adopted in this increment (`apps/voice-segmenter.c`). Our first-segment parameter corresponds to `first_segment_words`. NeMo documents the same short-first-segment pause measured in the first TB4 run.
2. **A different policy for the first segment** (NeMo, Pipecat). Adopted as the experimental `VoiceFirstSegment`. Pipecat's streaming-then-batch switch assumes a synthesizer with two modes; Piper has one, so for us it reduces to segment length.
3. **Remaining audio paces how text reaches the synthesizer** (LiveKit `SentenceStreamPacer`). This is the most transferable idea. When enough audio is queued, holding text gives longer segments, better prosody and fewer synthesis calls competing with generation for the lock. When audio runs low, the next segment is cut at the first allowed boundary. This needs no model knowledge: queued audio is already measured in seconds (`voice_playback_waiting`). It is a candidate for the next increment. It needs the segmenter to accept a "may cut now / prefer to wait" hint, which keeps segmentation and buffering separate.
4. **Startup lead** (HF `--playback-buffer-ms`, vLLM-Omni 2-chunk prebuffer, RealtimeTTS startup buffer). This corresponds to `VoicePlaybackLead`. Their values are 0.1–0.2 s because their producers run faster than real time. Ours is not much faster during generation, hence a lead of seconds. The matrix in this TB4 increment measures it.
5. **Adaptive target delay** (NetEq principles). Estimate the target lead from recent production-time statistics and observed underruns, increase it quickly after an underrun and decay it slowly. This is the "adaptive lead" in the roadmap. Do not port NetEq; time stretching to hide underruns would harm prosody here.
6. **Deadline-aware compute** (VoxServe). It maps to the backend lock, which could favour a synthesis call whose audio deadline is near over the next generation slice. This needs library-wide, client-neutral priority or deadlines, so it belongs to the cross-project note and future heterogeneous-compute work. Before considering it, measure the contention: how much generation slows while synthesizing, and how often an underrun coincides with a pending generation slice.
7. **Synthesis modalities** (LocalAI, Qwen3-TTS, vLLM-Omni). These are whole text, external segments (Piper now), incremental text into a persistent session, and native incremental audio. The PCM chunk queue with envelope events is already modality-neutral: any of them only queues PCM. The modality is a property of the synthesis capability, so it belongs in the VO2 descriptor (its "streaming mode" field) and is selected by the VO3 profile. With an incremental session, the segmenter becomes a prosody hint rather than a hard cut.
8. **Distinct ends** (vLLM-Omni `input.done`). End of text, end of synthesis and end of playback are separate events. The worker already records `llm_done` and `playback_done`. This increment adds `synthesis_end`, the time the last segment's audio is queued, so the three can be measured and cancellation can tell which work remains.
9. **Interruption drops queued audio** (HF s2s). This matches `voice_playback_abort`. For VO10 (barge-in), the useful extension is to keep four quantities apart: text generated, text synthesized, audio actually played (played bytes and the segments they cover), and text kept in history. The history policy for interrupted replies is not changed now.

## Relation to milestones

| Milestone | Relation |
|---|---|
| TB4 | Buffering, lead, playback continuity, distinct ends; pacing by remaining audio is the next candidate. |
| TB5 | Linguistic segmentation as its own component; first-segment policy; prosody-aware boundaries. |
| VO2 | Synthesis modality as a descriptor field (whole text, external segments, incremental text session, native incremental audio). |
| VO3 | Streaming parameters as profile settings, not constants. Lead and segmentation bounds per profile and guest capability. |
| VO10 | Barge-in: separate generated, synthesized, played and remembered text; drop queued audio on interruption (already done for Stop). |
| Heterogeneous compute (research) | Deadline or urgency information for scheduling, client-neutral, evaluated only after contention is measured. |

No new milestone. Mechanisms not adopted in this increment remain recorded here and in the streaming policy section of `docs/voice-roadmap.md`.
