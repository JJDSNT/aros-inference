# Conversational latency baseline (KITTY, hosted x86_64)

2026-12-13. Profile: reference pair `37ec9a91d0`, 2 GiB guest, AVX2
llama.cpp, Qwen2.5 1.5B Instruct Q4_K_M, JVscribe STT, Piper Faber pt-BR,
KITTY driving the voice worker. The worker now prints one `latency` line
per turn with marks on the monotonic clock it shares with its helpers;
`tests/voice/latency_report.py` tabulates them. Spoken turns are measured
from the end of speech (the last block the VAD classified as speech),
typed turns from the command's arrival.

Hypothesis: the wait the owner observed between the end of speech and
the audible reply is dominated by work that need not be on that path.

## Baseline

| Stage | Seconds | Notes |
|---|---:|---|
| End of speech → VAD endpoint | 0.14 | live microphone; the rule is 8 quiet 20 ms frames |
| Capture close | < 0.01 | |
| Features (`stt-fbank` helper) | 0.9–1.0 | the frontend itself takes 0.01 s; the rest is starting the helper |
| STT (`jvscribe-library` helper) | 2.7–3.2 | model load 2.2–2.6, inference 0.4–0.5 |
| LLM to first token | 3.9 / 6.6 cold; 2.9–3.4 with KV reuse; **14.2** after a prompt switch | prefill in 8-token microbatches |
| Generation after first token | 1.1–3.5 | 8–22 tokens, 6–7 tokens/s |
| Phonemization (helper) | 0.4 | |
| Synthesis (`piper-pcm` helper) | 5.1–6.0 | **model load 4.6–5.3**, inference 0.4–1.0 |
| To AHI submit | < 0.1 | the display starts here; the owner found it in step with the voice |
| **End of speech → audio** | **19.7** first spoken turn; **25.1** after typed turns | typed turns 10.0–12.7 from the command |

Raw logs and the table: [evidence/latency-2026-12-13](evidence/latency-2026-12-13/).
Replay turns have no real-time capture; the VAD figure comes from the
owner's live session with the physical microphone.

## Findings

1. **Repeated model loads: about 7 s per spoken turn.** STT and Piper are
   helpers that load their model at every turn (2.2–2.6 s and 4.6–5.3 s).
   With Qwen 1.5B loaded about 830 MB stay free; the STT and Piper
   sessions need about 100 and 75 MB, so both fit resident.
2. **Prompt switch discards the KV cache.** The system prompt changes once
   a turn was spoken (`make_prompt(..., captured)`). The first spoken turn
   after typed ones recomputed the whole history: 14.2 s to the first
   token. One stable system prompt keeps the prefix reusable.
3. **Prefill dominates the LLM's share.** Even with reuse, 2.9–3.4 s pass
   before the first token: the previous reply and the new message are
   recomputed in 8-token microbatches, chosen so a reused prefix gives the
   same result as a cleared cache (deterministic E4). The generated reply's
   tokens are not kept as reusable.
4. **Everything waits for the whole reply.** Phonemization starts after the
   last token, synthesis after the whole text, playback after all audio.
   The library already streams tokens (`InfGetPartial`), so the first
   sentence could be spoken while the rest is generated.
5. **Helper starts cost about 1 s** in the feature stage alone; each helper
   also passes data through RAM: files.
6. **VAD end detection is not a bottleneck** (0.14–0.16 s).

## Proposed order, highest gain first

1. Keep STT and Piper sessions resident in the worker; run the frontend
   and phonemizer in process. About 8 s less. This belongs to the
   reusable voice worker, not to KITTY.
2. One stable system prompt; keep the reply tokens reusable. Removes the
   14 s case and part of the per-turn prefill.
3. Sentence streaming: phonemize and synthesize each complete sentence as
   the tokens arrive, queue its audio and play it while the next one is
   synthesized; the envelope follows each queued piece so the display
   stays in step. Estimated first audio after the first sentence instead
   of after the whole reply.
4. Evaluate prefill: larger microbatches would be faster but change the
   numerics relative to the qualified E4 result; any change needs its own
   evidence and the owner's decision.
5. Incremental STT during speech: JVscribe here transcribes the whole
   utterance; once loading is gone its inference is 0.4–0.5 s, so this is
   low priority.

Estimated end of speech → audio after 1–3: about 5–6 s, from 20–25 s.
Each step is measured against this baseline before the next.

## Results per intervention (2026-12-13)

Same profile and scripts as the baseline; warm host file cache (the first
run after a host reboot loaded models 50% slower and is not used).

| Intervention | Stage | Baseline | After |
|---|---|---:|---:|
| Resident STT and Piper slots ([design](2026-12-13-voice-residency-design.md)) | STT | 2.7–3.2 s | 0.25–0.31 s |
| | Synthesis | 5.1–6.0 s | 0.41–1.0 s |
| One system prompt (the qualified typed prompt) | First token, first spoken turn after typed turns | 14.2 s | 4.9 s |
| `stt-fbank` linked with `--force-group-allocation` | Features | 0.9–1.0 s | 0.04 s |

| Turn | Baseline | After the three |
|---|---:|---:|
| First spoken turn (end of speech → audio) | 19.7 s | **6.9 s** |
| Typed turns 1–3 (command → audio) | 12.0 / 10.0 / 12.7 s | 8.0 / 5.9 / 8.1 s |
| Spoken turn after typed turns | 25.1 s | **8.9 s** |

The replies of the four-turn script are identical to the baseline's. A
longer unified prompt tried first answered "São Paulo" for the capital
and slowed the cold first token, so the worker keeps the qualified typed
prompt for every turn. Residency adapted in the small scalar profile:
both slots resident with 255–260 MB still free; the library's admission
decided. The helper start-up trace showed `stt-fbank` spent its second in
LoadSeg (C++ COMDAT sections, recorded in aros-matter as an AROS-wide
opportunity) and `piper-phonemize` 0.4 s in eSpeak NG start-up, a process
kept separate for licensing.

Checks passed after these changes: `voice-dialogue-ptbr`,
`spoken-dialogue`, `live-dialogue`, `dialogue-stop`, `worker-control`,
`kitty` (AVX2, Qwen 1.5B). Remaining on the path: first token 3–5 s
(prefill, 8-token microbatches kept), generation 1–3.5 s, phonemization
0.4 s, then TB4 streaming.

## TB4: streamed speech (2026-12-13)

Third intervention: generated text is segmented as it arrives (`apps/voice-segmenter.c`), each segment is phonemized and rendered with the resident TTS slot while generation continues in the library task, and the chunks play back to back through AHI double buffering (`apps/voice-playback.c`). KITTY appends the envelope of each chunk (`VOICE_ENVELOPE_MORE`) and restarts its timeline after an underrun (`VOICE_ENVELOPE` with `PLAYING`). Segmentation and buffering are separate components; their thresholds are experimental settings (`VoiceStreaming`, `VoiceFirstSegment`, `VoiceClauseAfter`, `VoicePlaybackLead` in ENV:), policy in [the roadmap](../../docs/voice-roadmap.md#streaming-speech-policy-refinement-of-tb4-and-tb5-2026-12-13), external references in [the references note](2026-12-13-streaming-speech-references.md).

**Policy matrix** (AVX2, Qwen2.5 1.5B, one boot, identical replies under every policy). Times relative to the end of generation, because generation time varied between runs of the same reply (host noise). [Evidence](evidence/tb4-streaming-2026-12-13/)

| Reply | Off | Immediate | Lead 2.5 s | First 40 chars | First 40 + lead 1.5 s |
|---|---:|---:|---:|---:|---:|
| Short (55 chars, 1 segment): audio after generation | +1.10 | +1.12 | +1.24 | +1.09 | +1.04 |
| Medium (86 chars, 1 segment) | +1.52 | +1.56 | +1.71 | +1.60 | +1.37 |
| Long (126 chars, 2 segments): audio after generation | +1.87 | −3.99 | +2.30 | −1.03 | −0.93 |
| Long: gap in playback | 0.02 | **4.14 (underrun)** | 0.01 | 0.02 | 0.03 |
| Long: end of playback after generation | 9.19 | 7.45 | 9.61 | 6.18 | 6.29 |

- Short and medium replies: no regression (one segment either way).
- Long replies: audio starts about 1 s before generation ends instead of 1.9 s after, and the reply finishes about 3 s sooner, without gaps, with the first segment at least 40 characters and a 1.5 s lead (the defaults now).
- Starting each segment at once gave a 4.1 s pause mid-reply: the first segment was 0.8 s of speech.
- **Contention:** synthesizing during generation slowed generation by 1.5–2.5 s through the library's backend lock; this bounds the net gain and is the measurement the deadline-scheduling research asked for before any scheduling change.

**Context and reply length.** The 32-token reply cap cut a long reply mid-word ("…substituir São"). The cap is now 64 tokens and the Session context 512 positions (experimental settings, [E4 contract](../../docs/e4-experimental.md)); history holds up to 8 turns, the context deciding how many fit. In a five-turn conversation the reply to "Você lembra qual é o meu nome?" was "Seu nome é João" with a 4-turn history (the turn with the name had been dropped) and "Sim, eu lembro. Você é Helena." with 8. Underruns seen: one 1.2–1.6 s pause in a 9.7 s reply (AVX2) and one 0.24–0.32 s pause at a sentence boundary on the slower scalar 0.5B profile; the adaptive lead recorded in the roadmap addresses them, outside this increment's scope.
