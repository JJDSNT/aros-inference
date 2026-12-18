# Model training, adaptation and personalization

Status: deferred cross-cutting research and architectural compatibility direction, recorded 2026-12-18. This document consolidates existing Voice and adaptive-execution directions with a broader model lifecycle hypothesis. It is not a new implementation authorization, stable ABI, or change to Express priorities. No separate training library, daemon, repository, universal trainer, or supported training framework is selected.

## 1. Distinct capabilities

| Capability | Meaning | Initial responsibility |
| --- | --- | --- |
| Inference | Evaluate a prepared model without requiring parameter updates | inference.library and its backend |
| Personalization / enrollment | Select a voice, record an activation pattern, extract a speaker embedding or supply reference conditioning, without necessarily changing model weights | Voice/Visual/application capability and compatible model adapter |
| Offline training / fine-tuning | Optimize model parameters or train adapters using an explicit dataset and training engine | Independent tooling or a future optional training component |
| Online/adaptive learning | Update supported session-local state or adaptable parameters as part of execution | Existing adaptive inference backend and session contract |
| Export / conversion / quantization | Produce an artifact compatible with a target runtime; conversion and quantization are not necessarily training | Versioned model-preparation tooling; backend validates compatibility |
| Model management | Discover, organize, verify, install and version artifacts | Optional Passarela, or conventional direct MODELS: artifacts |

A model family or inference backend need not support all categories. Training a model is not a prerequisite for using its compatible inference artifact; reference conditioning or enrolling an acoustic template is not weight training. Quantization may include calibration and some methods may require optimization; do not present every conversion as training. Preserve existing SNN/LIF adaptive-execution qualification and session isolation; do not replace it with a mandatory offline trainer.

## 2. Boundaries and present compatibility constraints

- Keep optimized numerical execution and model-specific training algorithms in the appropriate engines. inference.library is not required to become a full training framework. A future trainer may be native, host-side or an explicitly selected remote service, using specialized engines. Do not require a training runtime, GPU, Python, network or Passarela for normal inference.
- Do not rely on a permanently fixed set of pretrained models or hard-code user identity into a generic model ABI. Preserve explicit model/artifact identity, adapter/version compatibility, capability discovery and effective selection. Support parameter/conditioning inputs only when supported by the relevant backend. Existing resident inference may retain its qualified model-load constraints; preserve out-of-core compatibility.
- Distinguish an immutable base artifact, an independently versioned trained artifact or compatible adapter, and mutable per-user/per-session state. No implicit modification of shared weights, overwriting installed base models, automatic learning from conversations or reuse of one user's data for another. Backend-specific learning state may be exported/imported explicitly and versioned; preserve reset, isolation, cancellation and quiescence.
- A future training job has distinct dataset, optimizer/checkpoint, progress, cancellation, resource and failure semantics; do not assume it is a normal inference Request or a universal mandatory extension. Review an optional job contract only when justified by working implementations. Training and inference should coexist without unbounded resource monopolization; qualify concurrency, scheduling and memory admission rather than remove the current synchronization gate prematurely.
- Treat location separately from capability and artifact identity. Host-side training and conversion are legitimate initial paths; native training is a research opportunity where resource and engine evidence justify it. Remote training is opt-in with explicit destination, trust, data-egress and rights policy; never silently fall back to it.
- Keep device/format-specific internals opaque; use checked sizes, endian-independent artifact contracts and explicit provenance. No speculative ABI fields, plugin mechanism or format change is required simply to preserve these possibilities.

## 3. Voice — concrete use cases

### Personalized activation phrases / keyword spotting

Use the existing [wake-word roadmap](wake-word-roadmap.md) W7 and integrated VO2/VO3/VO5. Evaluate progressively:

1. Choose/import a compatible pretrained KWS model and phrase manifest; compare with an STT phrase-matching control where appropriate. Distinguish configurable text from a genuine acoustic detector.
2. Local enrollment of a small number of consented reference recordings, using a conventional acoustic-template candidate (e.g. MFCC/DTW as already noted in W7), or compatible feature/embedding extraction. This may avoid training neural weights altogether. A personal template is not proof of speaker identity or authorization.
3. Specialized neural KWS training or fine-tuning with positive examples, negatives/confusable phrases, multiple speakers and noise where appropriate. Begin with reproducible external training/export and test the resulting artifact directly on AROS; investigate native training only with evidence of feasible memory/time and engine support. No specific model architecture or number of recordings is mandated.

Keep enrollment, source capture, label/consent management, detector thresholds and event policy in the Voice capability or authorized client, not inference core. Use standard backend compatibility and explicit profile selection. Separate training/calibration from held-out data; measure false accepts per hour, false rejects, per-speaker/accent/noise behavior, latency, CPU, memory, reset/gap handling and continuous operation. Do not introduce authentication from wake recognition.

### Vocal identity and cloning

Reuse [TTS roadmap](tts-roadmap.md) TB5 and [integrated Voice roadmap](voice-roadmap.md#vocal-identity-and-expressive-synthesis-refinement-of-vo2-vo3-and-tb5-2026-12-13):

- Predefined voice or speaker ID selection is a configuration change.
- Speaker enrollment/embedding or reference-conditioned (zero-shot) synthesis may personalize an existing compatible synthesizer without training model weights. It may require a separate encoder and conditioning computation; qualify the actual model and adapter, language, quality and resource use, not a label alone.
- Fine-tuning a pretrained synthesizer, training a speaker adapter, or full TTS training is separate training work; evaluate only after a compatible baseline and rights/consent review. Full training is not a default requirement for cloning.
- Preserve explicit consent and voice rights for all speakers, recorded purpose/scope and intended use. Default to local processing and no implicit raw-recording or embedding persistence. Provide explicit enrollment, selection, deletion/revocation and retention controls; references/embeddings and trained voice adapters are sensitive identity data, not generic public models. Do not silently upload, publish, share or reuse them. Mark synthetic output and guard against deceptive impersonation in consumer-facing workflows; no speaker-authentication claim from generated speech or embeddings.

Qualify intelligibility, pronunciation/language (including pt-BR), speaker similarity with consented evaluation, artifact/model compatibility, artifacts in synthesized audio, real-time/streaming performance, resource footprint and failure/cleanup. Compare fixed references and reproducible inputs; report unsupported modalities and do not infer a capability from the existing Piper baseline.

The suite-level [native AI Preferences proposal](https://github.com/JJDSNT/aros-sapience/blob/main/docs/ai-preferences.md) records candidate user-facing profile selection, wake-word enrollment and personal voice workflows. It consumes qualified Voice/provider and optional training-tool contracts; it does not move training or inference into the UI, fix persistence, or change existing Voice Express gates.

## 4. Additional future candidates

- LLMs: parameter-efficient adaptation (including LoRA), full fine-tuning only where justified, independent adapter identity and base-model compatibility; avoid merging or modifying the installed base artifact in place.
- Visual: classifier training, transfer learning, reference conditioning or fine-tuning for image/audio-video models; personal or biometric references require explicit enrollment/rights and appropriate lifecycle; authentication policy remains outside inference core.
- Adaptive learning: build on existing SNN/LIF evidence; explore learning state persistence by backend, and distinguish checkpoints from published model artifacts. No equivalent online-learning guarantee for all backends.
- Model preparation: reproducible export/conversion, quantization, calibration, manifests, integrity checks and target compatibility (e.g. supported GGUF/ONNX/ORT/IFG1 paths as actually qualified). These are tooling responsibilities, not mandatory new core formats.

## 5. Artifact lifecycle and optional Passarela cooperation

A training or personalization tool may produce a conventional artifact or an explicitly managed package. Use existing [Inference/ModelHub integration contract](inference-modelhub-contract.md) and [shared MODELS: convention](architecture.md#shared-model-namespace-accepted-2026-12-14); Passarela is optional and does not execute training jobs by default. Do not introduce a PASSARELA: or TRAINING: assign, mandatory catalog dependency, or new package format as part of this direction.

Candidate metadata to evaluate using existing descriptors/manifests where possible: artifact digest, base artifact/version, training/adapter method and engine revision, data provenance/rights and consent status (not raw private data), preprocessing/tokenizer/feature contract, export/conversion/quantization settings, precision/format, target compatibility, validation and limits. Track checkpoints and partial outputs separately from complete accepted artifacts; only publish/register usable versions after explicit validation, preserve base/previous versions and provide rollback. For personal artifacts, storage and sharing are explicit; MODELS: is not a mandate to place raw recordings, personal templates or private datasets in a shared directory. No requirement to store or disclose raw private data in the catalog or provenance.

## 6. Deferred research sequence and acceptance

These are investigation checkpoints, not a new global milestone numbering or immediate deliverable:

- Inventory current W7, TB5, VO2/VO3/VO5 and SNN/LIF commitments and evidence; identify which requirements need enrollment, conditioning, offline training or adaptive execution.
- Compare a local acoustic enrollment control with a separately trained/exported KWS artifact; qualify native reuse through existing Voice profiles.
- Compare predefined and reference-conditioned voices, then investigate fine-tuning only where a compatible engine and real consumer need exist. Preserve privacy and explicit rights.
- Study reproducible host-side export/adapter training and optional native/remote feasibility; select mechanisms only after evidence of cost, quality, dependencies and resource use.
- Demonstrate artifact versioning, compatibility, activation/rollback and standalone direct use, optionally with Passarela. Compare output quality and resource costs, document reproducibility, numerical/functional acceptance and failure cleanup using the [backend integration guide](backend-integration.md).

The existing W7/TB5/VO milestones retain delivery authority; current Voice Express, KITTY, J0/J1, SNN and other accepted work is unchanged. Training work is not a prerequisite for existing voice delivery. No benchmarks or new implementation are asserted by this document; revisit when an application requires a concrete capability, and obtain authorization before launching implementation or selecting a new public ABI.
