# ISSUE-0022 — first native neural KWS replay

Owner priority: use KWS for the first generic additional fixed-tensor format
in inference.library. Use Piper and JVscribe to drive later contract work.
Pursue independent half-duplex integration and leave the three AEC engines
available with VO8 open.

## Hypothesis and acceptance

A bounded FP32 topology format can run trained models with two different
weight identities through the existing ncnn backend, Model, Session and
Request lifetimes. Replay must preserve host scores and native model
selection, produce a positive example and negative controls, and maintain
in-run exact results and session isolation under early coexistence. This
increment uses files in place of microphone capture.

## Implementation and provenance

[IFG1](../../docs/fixed-graph-experimental.md) supports a serial chain of
bounded generic operators, explicit NC/NCHW shapes, planar strides and finite
weights. The validated binary records generate the ncnn parameter stream.
There are no application-specific fields, executable model plugins or
unvalidated raw ncnn parameter imports. The original MNIST path still uses
its historical format. InfLoadModel explicitly selects IFG1. Request and
backend enumeration vectors are unchanged.

The native build uses the matched hosted x86_64 Developer SDK at AROS
`cf305037adbc34dbe47cc1777f2a560eda58232d`, GCC 10.5.0, and ncnn 20250503.
The E4 Llama CPU archives and accepted SmolLM2 artifact were staged in the
same 256 MiB non-SMP guest. [Build hashes](evidence/voice-fixed-graph/artifacts.log)

The two trained references are Tiny Keyword Spotting examples at
`a15fe434cfb7e5aa8af237b3aeb5ed1c7ee20045`. The repository source is GPL-3.0.
The example checkpoint and corpus terms remain separate and require further
review before distribution. Model artifacts and audio stay outside Git.
The converter uses TFLite schema 2.18.0, TFLite Runtime 2.14.0 and NumPy 1.26.4.
It folds the observed fixed reshape and dequantizes weights and biases
into FP32. No INT8 equivalence or corpus quality result is claimed.
[Source revision](https://github.com/hsiang26/tiny-keyword-spotting/tree/a15fe434cfb7e5aa8af237b3aeb5ed1c7ee20045)

## Executed evidence

- The C frontend and NumPy reference matched within 8.17e-8 on three
  PCM fixtures. The native CLI read 44.1 kHz mono PCM, generated MFCCs,
  explicitly loaded both IFG1 artifacts and executed via inference.library.
  The English model scored 0.959733605 on the synthetic phrase and below
  0.5 on silence and unrelated speech. The second model scored below 0.5
  on the same phrase. The original INT8 English score was 0.94921875.
  This verifies same-consumer model substitution with model-specific
  scores. The second model's positive phrase has yet to be exercised.
  [NumPy and TFLite](evidence/voice-fixed-graph/fixed-kws-feature.log) ·
  [FP32](evidence/voice-fixed-graph/fixed-kws-host.log) ·
  [Native](evidence/voice-fixed-graph/kws-long-baseline.log)
- A non-voice two-plane, 5×3 input to a spatial pooling graph returned
  3, 5, 103 and 105 through the same format. It exercised padded ncnn
  channel strides, derived spatial output metadata and rejection of
  trailing bytes and invalid sizes. The KWS client also checked unknown
  operations and truncated weights. [Spatial control](evidence/voice-fixed-graph/ifg-shape.log)
- The initial KWS client on the default shell stack reached its terminal
  marker and then hit a TLSF trap during exit. A 128 KiB shell control
  passed. The final client moves its feature arrays off its stack and the
  new inference path checks free stack before importing/evaluating. An
  explicit 16 KiB alternate stack was refused without entering ncnn.
  These isolate and bound the current supported configuration without
  asserting the exact corruption cause. [First fault](evidence/voice-fixed-graph/fixed-kws-aros-boot.log) ·
  [Short-stack control](evidence/voice-fixed-graph/kws-short-stack.log)
- The unpaced benchmark completed 220 batches of three requests in both
  runs. Two sessions retained one model and a third used the alternative.
  Each asynchronous result matched the synchronous reference exactly.
  Isolated, the maximum observed submit-to-completion interval was 45.309
  ms with zero requests over the diagnostic 120 ms threshold. Under
  overlapping SNN and language activity the maximum was 220.014 ms and
  45 of 660 were over 120 ms. The three measured workload intervals
  intersected for about 10 ms, and generation overlapped KWS for 2.82 s.
  SNN completed its adaptive reference and 25,600 ticks and language
  verified 16 tokens. This test observes queue, execution and notification
  time together on a non-SMP guest. It does not qualify continuous cadence.
  [KWS](evidence/voice-fixed-graph/kws-loaded-final.log) ·
  [SNN](evidence/voice-fixed-graph/kws-snn-loaded-final.log) ·
  [Language](evidence/voice-fixed-graph/kws-generation-final.log)
- The new module also passed the separate legacy MNIST, adaptive SNN and
  single-session 16-token language regression clients.
  [MNIST](evidence/voice-fixed-graph/kws-mnist-final.log) ·
  [SNN](evidence/voice-fixed-graph/kws-snn-final.log) ·
  [Language](evidence/voice-fixed-graph/kws-language-final.log)

## Independent host work

- Piper used a caller-provided ORT output buffer with the exact resolved
  shape for 20,736 samples and matched the allocated reference exactly.
  ORT rejected 10,368 samples for the same request. Together with the
  same-input/different-duration result this demonstrates the need for
  output admission and actual shape reporting. It does not establish a
  hard pre-execution allocation bound for Piper.
  [Caller buffer probe](evidence/voice-fixed-graph/piper-buffer-probe.log)
- JVscribe evaluated two different utterance lengths in one padded batch.
  At 94/320 input frames it returned scores shaped 2×78×500 and a separate
  length tensor of 22/78. The decoder used the lengths independently and
  retained the single-file hypotheses. This supplies a multiple-output and
  valid-length requirement beyond IFG1.
  [Batch control](evidence/voice-fixed-graph/jvscribe-batch-probe.log)
- An explicit WAV input to JVscribe produced the final transcript
  `olá mundo`, after which Faber produced a 31,232-sample response at
  22,050 Hz. The host pipeline uses independent engine selections and
  deterministic text routing. Microphone capture, playback, push-to-talk UI,
  mute/gating and native STT/TTS integration remain open.
  [File-to-file turn](evidence/voice-fixed-graph/half-duplex-host.log)

## What remains

Advance KWS with a licensed held-out corpus, positive evidence for both
selection identities, continuous replay and merged queue/compute
instrumentation before changing scheduling. Qualify AHI capture and VAD
endpointing alongside that work. Keep Piper/JVscribe native tensor and
allocation experiments separate from the current SDK. VO8 stays open for
the measured delay and scheduling cases, with the three candidates intact.
