# AROS Inference

`inference.library` is a native, disk-loadable inference runtime for AROS. Applications use it to load models, create isolated sessions, and submit requests for evaluation, adaptive neural execution, or text generation. The public SDK and ABI are experimental.

## Model storage convention

`MODELS:` is the shared default assign with Passarela; direct model loading remains independent. See [integration contract](docs/inference-modelhub-contract.md). No OCI, ModelPack or SQLite dependency is required by inference.library.

## Architecture

The library exposes a common Model, Session, and Request interface with typed tensors and explicit model format and backend selection. Applications can query capabilities before loading a model. Each backend handles its own model formats and execution, while the library manages request and resource lifetimes. Synchronous execution and bounded asynchronous requests share the same model and session contracts. Asynchronous clients receive native Exec notifications, with cancellation and terminal completion defined by the lifecycle contract. Backend execution currently shares a serialization gate. [Architecture](docs/architecture.md) · [Asynchronous SDK](docs/e3-experimental.md)

Qualified backends currently execute on the CPU. The long-term design separates inference from hardware-specific execution so appropriate backends can use CPUs, GPUs, NPUs, TPUs, FPGAs, or virtual accelerators as those paths are validated. General compute and accelerator work is at the research and proof-of-concept stage. Applications can use the library on its own, and optional cooperation with `agents.library` and `mcp.library` has been qualified in a bounded hosted loopback profile. [Scope decision](docs/adr/0001-inference-first.md) · [Integration qualification](docs/e5-qualification.md)

For contributors extending an engine or adding an execution provider, see the [backend integration and qualification guide](docs/backend-integration.md), including the matched standalone/integrated overhead protocol and ONNX Runtime WebGPU case study.

## Qualified library capabilities

| Backend | Scope on AROS hosted x86_64 |
| --- | --- |
| **ncnn CPU** | FP32 evaluation of the trained MNIST classifier and bounded fixed-shape graphs through the experimental IFG1 format, demonstrated with two trained keyword-spotting models. [MNIST validation](docs/build-e1.md) · [IFG1 contract](docs/fixed-graph-experimental.md) |
| **Native C SNN/LIF** | Temporal execution, adaptive learning, reset, and learned-state import and export, with independent mutable state per session. [SNN validation](docs/build-e2.md) |
| **llama.cpp CPU** | Optional static backend for bounded GGUF text generation. The qualified SmolLM2 Q4_K_M profile exercises deterministic generation, partial results, backpressure, and cancellation. [Language SDK](docs/e4-experimental.md) · [Acceptance results](AI_context/research/2026-12-08-e4-acceptance.md) |
| **ONNX Runtime CPU** | Optional reduced `stt` and `tts` profiles share the same Model/Session/Request backend and generic synchronous named tensor binding. The qualified models use FP32 and INT64 buffers and dynamic output lengths. Each profile includes its model's required CPU operators and types. [ONNX Runtime port](ports/onnxruntime/README.md) |

## Voice support

- **Neural keyword spotting (KWS).** Two trained models run through `inference.library` using IFG1. Controlled hosted tests qualified PCM replay and live capture through AHI, including explicit model selection, session isolation, and gap recovery. Live capture used the qualified AHI/ALSA branch. [KWS qualification](AI_context/research/2026-12-09-kws-ahi.md)
- **Standalone audio components.** WebRTC VAD passed hosted replay and controlled live AHI tests for speech onset, endpointing, and gap recovery. WebRTC AEC3 and fixed- and floating-point SpeexDSP passed native replay controls. Echo cancellation quality and live duplex qualification remain open. [AHI/VAD qualification](AI_context/research/2026-12-09-ahi-vad.md) · [Native port results](AI_context/research/evidence/unified-build/hosted-components.txt)
- **Brazilian Portuguese recognition.** The optional `stt` profile ran JVscribe through the native acoustic frontend and the shared ONNX backend on two PCM replays. Both transcripts and every CTC frame decision matched Linux. Live STT and streaming remain open. [JVscribe integration](AI_context/research/2026-12-11-jvscribe-inference-library.md)
- **Brazilian Portuguese synthesis.** The optional `tts` profile renders Piper Faber as 22,050 Hz mono PCM. The separate native eSpeak NG frontend converts UTF-8 text to model IDs, and the Shell tools join multiple sentences into one PCM file. Streaming and live dialogue integration remain open. [Native Piper text](ports/espeak-ng/README.md)
- **Half-duplex voice turn.** A controlled hosted test closes live AHI capture before JVscribe recognition, synthesizes a fixed Piper Faber response and verifies AHI playback on the WSLg monitor. [VO9 qualification](AI_context/research/2026-12-11-half-duplex-ahi-voice.md)

The voice roadmap records the current qualification and implementation
gaps by milestone. [VO0–VO8 status](docs/voice-roadmap.md#qualification-and-open-work-through-vo8)

## Platforms and build

**AROS hosted x86_64** is the qualified native platform. Linux x86_64 provides the build host and reference tests. m68k has limited compile and endian-path evidence, and AArch64 remains outside the qualified build and runtime profiles. With the current central SDK, the integrated language profile passed at **320 MiB** of guest RAM. Compatibility at **256 MiB** remains open. [Platform and port evidence](AI_context/issues/ISSUE-0024.md)

Build on Linux with GNU Make, Python 3.11 or newer, a C compiler, CMake, Ninja, curl, GNU tar, patch, and sha256sum. Select the qualified hosted x86_64 GCC 10.5.0 and SDK pair with `AROS_SDK` if it is installed outside the default `~/aros-sdk/hosted-x86_64/current`. The build guide lists additional host tools for the standalone ports and tests. [Build prerequisites and outputs](docs/build.md)

```sh
make hosted-x86_64-core        # ncnn and SNN
make hosted-x86_64-language    # core plus llama.cpp
make hosted-x86_64-stt         # core plus the JVscribe ORT CPU profile
make hosted-x86_64-tts         # core plus the Piper Faber ORT CPU profile
make hosted-x86_64-all         # all profiles and standalone ports
make check-hosted-x86_64-all   # build prerequisites and run native smoke tests
```

The Makefile acquires and verifies pinned sources and stages artifacts under `.inference-build/hosted-x86_64/`. Test targets acquire their own fixtures and run in writable copies of the qualified guest. Run `make help` for individual component targets. [Build and test guide](docs/build.md) · [Native regression results](AI_context/research/evidence/unified-build/hosted-components.txt)

## Roadmap and documentation

The roadmap tracks integrated voice, broader multimodal inference, accelerator research, and optional inference services. Future capabilities are qualified by backend, model, and platform. [Project roadmap](docs/roadmap.md) · [Vision](docs/vision.md)

- [Architecture and execution model](docs/architecture.md)
- [Experimental SDK contracts](docs/experimental-contract.md) · [Asynchronous requests](docs/e3-experimental.md) · [Language generation](docs/e4-experimental.md)
- [Voice architecture and roadmap](docs/voice-roadmap.md) · [Optional agent cooperation](docs/voice-agents-integration.md)
- [Port reproducibility](docs/aros-port-reproducibility.md) · [Research references](docs/references.md)

[MIT license](LICENSE). Third-party sources and models retain their own notices.

Conventional models under MODELS: remain directly usable without Passarela. Optional managed stores are segregated; applications resolve managed components and hold leases through Passarela, without adding a mandatory Inference dependency.
