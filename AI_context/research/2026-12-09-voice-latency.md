# ISSUE-0022 — paced latency, acoustic controls and typed neural probes

This increment keeps IFG1 and the public SDK unchanged. The target remains the
non-SMP hosted x86_64 image matching Developer SDK source
`cf305037adbc34dbe47cc1777f2a560eda58232d` and GCC 10.5.0. Inputs, complete
local traces and build products live under `.voice-work/`.

## Paced KWS and contention

Hypothesis: the visible tail reflects ready-queue waits and generation holding
the existing backend gate as well as hosted scheduling. The diagnostic build
records admission, dispatch, acquisition, completion and publication/receipt
timestamps in a bounded per-context buffer and dumps it at close. Default
builds exclude trace storage and clock calls. No scheduler logic changed.
Each run requests 100 nominal 120 ms windows with three inference requests per
delivered window. When a prior batch overruns, replay skips windows that would
have arrived while busy and resumes at the next eligible window. This is
synthetic pacing, without live audio or callback latency.

| Condition | Admission→observed p50 / p95 / p99 | Ready wait p99 | Backend gate wait p99 | Skipped windows |
|---|---:|---:|---:|---:|
| Idle | 10.0 / 30.0 / 30.0 ms | 30.0 ms | 0 | 0/100 |
| SNN and language | 20.1 / 190.0 / 254.8 ms | 245.2 ms | 140.0 ms | 18/100 |
| Host pinned, idle | 9.8 / 30.3 / 34.8 ms | 34.8 ms | 0 | 0/100 |
| Same CPU, host busy-loop | 20.0 / 41.8 / 47.5 ms | 45.0 ms | 0 | 0/100 |

All 82 delivered loaded windows completed with the exact replay scores. There
were 14 recovered skip bursts of at most two consecutive windows, and 30 of
246 delivered requests exceeded 120 ms. The ready depth never exceeded
three, as intended by the producer. Those counts characterize this producer
and do not test a saturated 32-entry library queue. The traces have no drops.
The SNN check completed inside the generation and KWS intervals and verified
its existing reference. Language verified 16 tokens.

The source explains the idle component: an orphan-aware worker with no ready
work calls Delay(2), and successful admission does not signal that idle path.
A queued request can therefore wait for a polling interval even with an
uncontended backend. In the loaded trace, the head request may wait for the
gate and leave the other two in the ready queue. The phase percentiles are
computed independently and cannot be added. Generation measured a 1,365 ms
wall hold for the five-token prefill, which finished just before the paced
KWS measurement started. Individual one-token decode holds had a 220 ms
median and 285 ms maximum. Shrinking polling latency alone would leave this
generation granularity. A timed wait/wake experiment that preserves orphan
handling is a narrower candidate than changing the scheduler. Revisit
generation slice and gate ownership only with additional parity evidence.

The guest clock and task accounting are too coarse to interpret the
zero-valued KWS per-call CPU samples as zero execution. In a non-traced
synchronous control, 500 identical executes took 359.928 ms wall and
364.305 ms charged task CPU, about 0.73 ms/request including loop and
binding checks. The separate same-CPU host load comparison increased ready
and notification delay while backend wait stayed zero. It does not establish
tail behavior of physical hardware. [Percentiles and raw traces](evidence/voice-trace/)

## AHI, VAD and real-speech negatives

The read-only AHI probe enumerated one mode, ALSA stereo, with recording and
full duplex both false. It opened AHI_NO_UNIT and never requested capture.
The matched hosted image still lacks a verified recording driver. VAD replay
now uses shared endpoint policy for energy/WebRTC inputs. WebRTC emitted
onset at frame 25 and endpoint at 181. An injected gap at frame 60 reset both
the endpoint state and classifier and allowed a fresh onset at frame 61.
These are decision frame indices on one fixture. Live pre-roll, loss handling
and acoustic endpoint quality still require a recording path.

The first 20 clips from the pinned LibriSpeech dummy clean subset represented
one speaker. With 1 s windows at 100 ms hop, the English model fired on 4 of
1,689 clean speech windows and 16 of 1,689 windows with seeded 10 dB SNR
white noise at threshold 0.5. It also fired on the synthetic confusable
`Hey a sister` with score 0.949, while the other two near phrases remained
below threshold. Raw overlapping window counts are not false accepts/hour.
The corpus derives from LibriSpeech (CC BY 4.0); no speech copy is committed.
Positive examples from real speakers and a broader held-out cohort are
still needed. [Corpus results](evidence/voice-trace/kws-corpus.log) ·
[Pinned sample](https://huggingface.co/datasets/hf-internal-testing/librispeech_asr_dummy/blob/5be9148/clean/validation-00000-of-00001.parquet) ·
[LibriSpeech](https://www.openslr.org/12/)

## Native operators and backend decision

Both controls isolate real trained operations from the pinned ONNX models
and execute a small native x86_64 C probe, separately from inference.library.
They test tensor layout and caller capacity without establishing full model
execution, throughput or a runtime choice.

- Faber Gather used the actual 256×192 embedding table and INT64 phoneme IDs
  for two phrases. The 13- and 31-token results matched the extracted ORT
  operator exactly. A short buffer and out-of-range token were rejected
  before writing. This demonstrates typed inputs and variable result size,
  alongside the existing variable-duration waveform evidence.
- JVscribe used actual quantized encoder features from a Faber utterance,
  trained U8×I8 MatMulInteger parameters and INT32 results for 8 and 16
  frames. The native calculation matched an independent centered INT32
  accumulation. Host ORT differed in 16/4,000 and 32/8,000 accumulations,
  with maximum difference 2,571. An independent emulation of adjacent
  products saturated to INT16 before summation reproduced the host values
  exactly. This is an arithmetic reference discrepancy, not a WER result
  or proof of the machine instruction used. Backend parity must specify
  the arithmetic path and include full logits and transcripts.
  [ORT quantization notes](https://onnxruntime.ai/docs/performance/model-optimizations/quantization.html)

Retain IFG1 for fixed graphs. One candidate is an explicitly selectable,
reduced ONNX/ORT CPU backend that accepts the original graphs after auditing
operator coverage, portable threading, allocation and resource limits.
Another is offline bounded lowering to a more capable native backend,
provided it preserves dynamic axes, valid lengths and quantization
arithmetic. Isolated C kernels serve as parity references and do not replace
a graph runtime. The public extension should be generic across candidates:
typed and named bindings, known maxima independently of actual dimensions,
per-result valid lengths, and a defined short-output response without
partial writes. The next decisive gate is a closed-loop native model run
with exact model digests, controlled peak workspace and cancellation. The
host JVscribe→Faber WAV turn remains the reference for the eventual native
chain without KWS, agents or AEC.

ORT 1.22.1 converted both full models for amd64 with Runtime optimization
and type reduction. The resulting Faber and JVscribe packages were 61 and
68 MiB on disk. With the full host runtime, JVscribe matched all three
ONNX transcripts and both valid batch lengths. Faber matched sample
counts, exact repeat within each format and output-buffer checks. Its
PCM hashes differed between ONNX and ORT for all three phrases. Compare
waveform errors under matched optimization settings before claiming
numerical parity. These conversions generated the operator/type manifest
for a reduced build. The controls still used the full host runtime.
[JVscribe runs](evidence/voice-trace/ort-candidates-jv.log) ·
[Faber runs](evidence/voice-trace/ort-candidates-piper.log)

## VO8 remains independent

All three candidates ran a continuous host test with an echo delay jump from
15 to 65 ms at 3 s, without a stream gap. AEC3 retained 12.17 dB ERLE in the
first 250 ms after the jump and was over 20 dB by the fourth window. Both
SpeexDSP variants dropped below 0 dB initially and stayed below 1 dB until
local speech entered two seconds later. This synthetic change is evidence
for further recovery tuning while keeping explicit engine choice.
[Path-change probes](evidence/voice-trace/)
