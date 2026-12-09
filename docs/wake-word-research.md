# Wake-word detection research

Date: 2026-12-09. Exploratory, owner-authorized documentation only. No implementation, ABI change, new repository or E6/E7 reprioritization. Pestinha remains the current priority.

## Objective and boundary

Investigate local, continuously listening keyword spotting (KWS) for AROS, with configurable phrases such as "Hey Kitty" and "Hey AROS". A wake event is not speech recognition, speaker authentication or authorization to execute a command. Conventional applications must be able to consume events without agents or MCP. Keep capture, audio preprocessing, threshold policy and phrase registration outside inference.library; backend owns model execution and session state. A future service may share capture and distribute bounded Exec notifications. Packaging as a library or separate project is undecided.

## Candidate inventory

| Project | Research value | Licensing / status |
|---|---|---|
| [microWakeWord](https://github.com/kahrendt/microWakeWord) | Embedded streaming neural KWS; 16 kHz mono, 40 features per 10 ms, 30 ms analysis window, streaming MixConv and quantization | Audit code, frontend, model and training data separately |
| [openWakeWord](https://github.com/dscripka/openWakeWord) | Shared acoustic feature/embedding pipeline and phrase classifiers; ONNX/TFLite conversion candidate | Apache-2.0 code; reported pretrained weights CC BY-NC-SA 4.0, unsuitable for unrestricted distribution; verify each artifact |
| [PocketSphinx](https://github.com/cmusphinx/pocketsphinx) | Native C keyword search baseline, avoids neural runtime dependency | BSD-style code reported; verify acoustic model and dictionary terms |
| [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) | Streaming transducer keyword spotting; compare configurable keyword support | Apache-2.0 code reported; model-specific terms |
| [Mycroft Precise](https://github.com/MycroftAI/mycroft-precise) | Historical neural wake-word reference | Audit maintenance, runtime and licenses |
| [Local Wake](https://github.com/OpenVoiceOS/ovos-ww-plugin-local-wake) | Enrollment-based personalization lead; verify actual algorithm and dependencies | Unverified |
| [Porcupine](https://github.com/Picovoice/porcupine) | Embedded performance comparison only | Proprietary engine; not a preferred dependency |

Primary source findings: microWakeWord upstream README documents streaming feature extraction, ambient false-accept evaluation and quantization; openWakeWord upstream README identifies Apache-2.0 software. Additional candidates and artifact terms are leads, not completed source audits. Pin revisions before experiments. Do not import models or datasets until redistribution, derivative and commercial-use rights are established. Synthetic speech generator and voice-model terms also require review.

## Proposed experiments (not authorized implementation)

1. Audit current AROS AHI recording APIs and actual driver support, including hosted capture. Start with prerecorded PCM to separate detector feasibility from driver availability. Normalize to the model's required sample rate, channels and representation. Test clipping, silence, discontinuities and overruns.
2. Host reference: pin one model, frontend and runtime; record feature tensors, per-window scores and trigger decisions. Compare microWakeWord first, openWakeWord second and PocketSphinx as a C baseline. Investigate Portuguese and English phrases, short ambiguous names versus multiword phrases, and speaker-independent versus enrolled detection.
3. Audit conversion to the existing ncnn 20250503 reduced CPU FP32 backend: operator coverage, shapes, quantization, explicit recurrent/cache tensors and preprocessing parity. Compare fixed-window stateless evaluation with streaming explicit state; do not assume existing SNN or language session state applies. If conversion fails, compare bounded C/TFLite Micro alternative before proposing a backend. No new ABI by default.
4. Compare native outputs against host fixtures using matching SDK/image and disk-loaded inference.library. Hosted x86_64 first. Measure guest CPU, peak/steady memory, stack, deadline misses, queue latency and contention with SNN and generation. Existing serialized execution gate may delay audio inference; measure before proposing parallelism or scheduling changes. No m68k, SMP or physical driver qualification implied.
5. Measure false accepts/hour on long held-out ambient speech/music/noise, false rejects on held-out speakers and accents, trigger latency percentiles, duplicate triggers and recovery after capture gaps. Freeze test corpus and thresholds before final evaluation. Synthetic samples alone cannot qualify real microphone use. Compare one and multiple phrases, shared features where applicable.
6. If evidence warrants, prototype a separate native consumer with bounded PCM ring, explicit overflow/reset policy, per-stream state, cooldown and bounded event delivery. No allocation or inference in audio interrupt callbacks. Preserve Request cancellation, terminal acknowledgement and quiescence; stop capture and drain before freeing buffers. Test start/stop, device loss, repeated open/close, concurrent clients and expunge.

## Privacy and integration

Opt-in microphone capture, visible listening state, mute/disable, no persistent raw audio by default, no network transmission by default. Wake event contains phrase ID, timestamp and score, not unrestricted command authority. Subsequent speech-to-text is a separate optional stage. Avoid activation by the application's own synthesized voice; investigate echo suppression or explicit playback gating. Multiple clients need quotas, registration ownership and safe deregistration. AROS shared address space limits isolation claims.

Pestinha may react visually to wake events; agents.library may consume them as observations or activation requests; MCP is optional for subsequent authorized tool use. No dependency from inference.library to either library. A reusable service or wakeword.library is a later decision based on actual consumer and capture evidence.

## Decision gates

Document model provenance, reproducible host parity, native resource measurements, real audio accuracy and coexistence before recommending an implementation. Define acceptance thresholds from measured workload and intended environment, not arbitrary promises. No port, capture support, model compatibility, real-time guarantee or accuracy has been demonstrated by this research. See [architecture](architecture.md), [roadmap](roadmap.md) and [current state](../AI_context/current_state.md).


## Second research increment — 2026-12-09

Upstream documentation findings, not executed tests or pinned source audits:

- [Tiny Keyword Spotting](https://github.com/hsiang26/tiny-keyword-spotting): reported ~47 KB INT8 DS-CNN, 1 s window, 49x10 MFCC input, 100–120 ms inference cadence, two output classes. Fixed-window stateless inference is a particularly useful first ncnn compatibility experiment; verify depthwise convolution, layout, preprocessing and FP32 export. English/Chinese training paths; Portuguese untested. Audit code, weights and training sources.
- [ONNX WakeWord](https://github.com/voicute/onnx-wakeword): reported v12 ~231 KB FP32 ONNX / ~102 KB INT8 TFLite, causal TCN, multiple keywords. Online custom training and model licensing are separate dependencies; Portuguese not listed. Vendor timing claims are not AROS benchmarks.
- [Custom Wake Word](https://github.com/IVNsell/custom-wake-word): local training from recordings, openWakeWord embeddings plus ONNX classifier, optional MFCC/DTW verifier. Audit embedding rights and dependencies. Compare bounded native C MFCC/DTW enrollment baseline; not speaker authentication.
- [TinyKW](https://github.com/voyelle-io/tinykw): C API but precompiled binaries and noncommercial license; exclude as libre production dependency.
- [ESPHome streaming implementation](https://api-docs.esphome.io/streaming__model_8h_source): model-specific tensor arena, separate 1024-byte variable arena, sliding probability history and VAD gating. The variable arena is not total runtime memory. [microWakeWord upstream](https://github.com/kahrendt/microWakeWord) documents 10 ms feature stride and 30 ms inference cadence, about 33 calls/s.

Compare fixed-window DS-CNN first for reuse of existing stateless ncnn contract, streaming microWakeWord second for compute efficiency, and PocketSphinx/native MFCC-DTW as independent controls. This is experiment ordering, not backend selection. Measure frontend and inference separately; model file size is not RAM or CPU cost. At 16 kHz mono signed 16-bit PCM, one second is 32,000 bytes; 49x10 FP32 features are 1,960 bytes before workspace. Tiny Keyword Spotting uses 44.1 kHz internally, so its actual one-second PCM buffer at that rate is 88,200 bytes; do not silently substitute a 16 kHz frontend.

Shared audio capture and bounded PCM buffering can support KWS, VAD and subsequent STT, but feature representations may differ. VAD is optional gating, not a substitute for keyword detection; retain enough pre-roll and test clipped onset/false rejection. STT activates only after wake or explicit user request. No AHI driver audit or ncnn conversion was completed in this increment. No implementation, new dependency or roadmap change authorized.

## Architecture follow-up

See [proposed native wake-word architecture](wake-word-architecture.md) for the third research increment: ESPHome source observations, owner-task design, bounded capture, detector adapters, registration/event ownership and qualification gates. AHI recording details remain unverified. No implementation or roadmap change.
