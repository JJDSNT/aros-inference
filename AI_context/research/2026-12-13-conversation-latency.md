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
