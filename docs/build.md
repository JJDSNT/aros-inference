# Build inference.library

Use GNU Make and Python 3.11 or later on a Linux build host, with a C
compiler, CMake, Ninja, curl, GNU tar, patch and sha256sum. Install the
qualified hosted x86_64 application toolchain and SDK as a pair. The
default is `~/aros-sdk/hosted-x86_64/current`. Set `AROS_SDK` to the
pair's installation directory to select another qualified installation.
[Toolchain policy](https://github.com/JJDSNT/aros-matter/blob/main/docs/toolchain-policy.md)

| Target | Contents | Stage |
|---|---|---|
| `make hosted-x86_64-core` | ncnn and native SNN | `.inference-build/hosted-x86_64/core` |
| `make hosted-x86_64-language` | Core plus static llama.cpp and its standalone control | `.inference-build/hosted-x86_64/language` |
| `make hosted-x86_64-onnxruntime` | Static Basic CPU INT64 graph and platform controls | `.inference-build/hosted-x86_64/onnxruntime` |
| `make hosted-x86_64-webrtc` | WebRTC AEC3 and VAD controls | `.inference-build/hosted-x86_64/webrtc` |
| `make hosted-x86_64-speexdsp` | Fixed and floating point echo cancellation controls | `.inference-build/hosted-x86_64/speexdsp` |
| `make hosted-x86_64-jvscribe-frontend` | Kaldi-native-fbank feature extraction with KissFFT | `.inference-build/hosted-x86_64/jvscribe-frontend` |
| `make hosted-x86_64-stt` | Core plus the optional ORT CPU backend with the reduced JVscribe profile | `.inference-build/hosted-x86_64/stt` |
| `make hosted-x86_64-jvscribe-ort` | Standalone CPU ORT graph probe with the JVscribe operator and type set | `.inference-build/hosted-x86_64/jvscribe-ort` |
| `make hosted-x86_64-tts` | Core plus the optional ORT CPU backend with the reduced Piper Faber profile | `.inference-build/hosted-x86_64/tts` |

Run the target from the checkout root. Make verifies the selected
compiler, linker, SDK and runtime fingerprints. It downloads the locked
source archives, applies the port patches, builds the matching host
genmodule and produces `Libs/inference.library`, independent clients in
`C/` and SDK headers in `Developer/include/` under the stage.
[Pinned sources and notices](../ports/sources.tsv)

Use `make hosted-x86_64-all` to build all library profiles and all
standalone components. Each stage has its own `C/` directory. Use an
individual target when working on one component. The aggregate includes the
larger ONNX Runtime build. The standalone components exercise the ports
independently of the library API.

Install `unzip` for the archive and wheel inputs and `pkg-config` for
WebRTC. The Makefile obtains and verifies Meson and the native ORT
build-time Python FlatBuffers wheel. It uses the separate
[ORT source lock](../ports/onnxruntime/sources.tsv) for that runtime.

`BUILD_JOBS` sets the native compilation parallelism. An unchanged
build reuses the port archives and staged outputs. Changing project
sources rebuilds the stage while retaining compatible port artifacts.
The stage link updates after all outputs have been produced.
The reduced ONNX Runtime profiles reuse one incremental CMake workspace per
SDK and port revision. Each profile publishes its own executable with
its selected operator and type set.
`INFERENCE_TEST_ALLOCATIONS=1` and `INFERENCE_TRACE_REQUESTS=1` select
separate instrumentation stages with `-alloc` and `-trace` suffixes.

`make clean` removes generated sources, intermediates and stages while
retaining the verified downloads. `make distclean` removes the download
cache as well. The Makefile lists the qualified targets with `make help`.

Run verification on a writable copy of the paired guest. Model fixtures
are test inputs supplied separately from the build. Use
[E1](build-e1.md) for MNIST and [E2](build-e2.md) for nested ncnn/SNN.
The integrated language profile of the central pair was qualified at
320 MiB. Its 256 MiB integrated compatibility remains pending.
[Language controls](../tests/e4/README.md) · [Port evidence](../AI_context/issues/ISSUE-0024.md)

[Clean clone and native regression results](../AI_context/research/evidence/unified-build/hosted-x86_64.txt)

## Native smoke tests

Run `make check-hosted-x86_64-all` for the bounded suite, or prefix any
profile or component target with `check-` to test it individually.
Make builds the target first. Each regression composes its guest from
read-only layers (the qualified guest, then the stages and fixtures it
adds) and a writable layer of its own, so no run copies the image or a
model. It retains its logs and that writable layer (`guest-upper`, linked
as `guest`) with a record of the layers under
`.inference-build/work/checks/`. `INFERENCE_KEEP_GUEST=1` also keeps a full
guest for diagnosis, for 7 days. Checks refuse to start below the
free-space floors of aros-sdk POLICY section 6. `make check-test-storage`
tests this mechanism without AROS. [ISSUE-0030](../AI_context/issues/ISSUE-0030.md)

The ONNX Runtime check uses `xvfb-run` and `xauth` for the qualified
hosted boot configuration. The core check uses `uv` for the pinned CPython 3.11 MNIST converter
environment. The core and language checks acquire their models by hash
from the [test-only lock](../tests/hosted-fixtures.tsv). The ONNX Runtime
check verifies the committed synthetic graph against the
[fixture lock](../ports/onnxruntime/fixture.sha256). The other checks
generate short PCM controls. The language check exercises the qualified
320 MiB integrated profile.

Run `make check-hosted-x86_64-jvscribe-ort` for the separate two-utterance
VO6 check. It builds the graph probe and frontend, acquires the locked
model and test audio inputs, and compares native PCM features, CTC
scores, valid lengths and transcripts with Linux. Install `uv`,
`ffmpeg`, `xvfb-run` and `xauth`. The test uses a pinned CPython 3.11
environment, checks the generated PCM digests and boots a guest configured
with 512 MiB. The prior PCM reference used FFmpeg 6.1.1. The check is
opt-in and the bounded aggregate continues to exercise the smaller ORT
INT64 control.

Run `make check-hosted-x86_64-stt` to qualify the integrated replay.
Vector backends need the hosted XSAVE task state from
[AROS PR #2659](https://github.com/aros-development-team/AROS/pull/2659),
which the reference pair carries since 2026-12-13 (`37ec9a91d0`); set
`AROS_TEST_KERNEL` only to test another kernel build, which the check
overlays in private guest copies and records by digest. The native client opens the staged library from disk
and verifies both transcripts, short-buffer handling and expunge. The
integrated STT check is opt-in.
[Integration results](../AI_context/research/2026-12-11-jvscribe-inference-library.md)

Run `make check-hosted-x86_64-tts` for the Piper Faber replay. It uses
the same 512 MiB guest as the integrated JVscribe check. The test acquires the
locked model and voice config, uses the pinned Linux phonemizer to
prepare INT64 tokens, and verifies the converted model operator and type
manifest. The native client synthesizes signed 16-bit mono PCM at 22,050 Hz
and the test compares it with Linux and retains WAVs in the check
directory. The build target itself needs no model or phonemizer.

Run `make hosted-x86_64-piper-text` to build the native Piper text tools.
`make check-hosted-x86_64-piper-text` uses the same kernel overlay to
compare native text-to-PCM against the pinned Linux reference. See the
[deployment and Shell commands](../ports/espeak-ng/README.md).

Run `make hosted-x86_64-spoken-dialogue` to build the combined llama.cpp
and Piper ORT profile and its Shell tools. Install the `dialogue` profile's
`Libs/inference.library`, `C/voice-dialogue`, `C/voice-worker` and the
Piper text tools from their respective stages. `voice-dialogue` starts
`voice-worker` from its own directory; the worker holds the model and
history and runs the capture, STT and synthesis tools in its process. Put the prepared Faber ORT model and map in
`SYS:Voice/faber.ort` and `SYS:Voice/faber.map` alongside the eSpeak data.
Start the application with `C:voice-dialogue model.gguf --speak`.
Use a ChatML model and enter one UTF-8 turn per line. The application
plays each complete reply through AHI unit 0 before reading the next turn.

The opt-in `check-hosted-x86_64-spoken-dialogue` target stages the locked
Qwen and Faber fixtures and records the selected Pulse monitor. The
reference pair carries the kernel fix and the ALSA driver of AROS PR #2620;
`AROS_TEST_KERNEL`, `AROS_TEST_AHI_DEVICE` and `AROS_TEST_AHI_DRIVER`
replace them only to test other builds. The test defaults to `RDPSink` and allows
`AROS_TEST_PULSE_SINK` to select another route.

The `check-hosted-x86_64-live-dialogue` target uses the same setup
and routes two controlled Portuguese utterances through AHI capture and
WebRTC VAD. It checks the native JVscribe transcript, submitted ChatML
context and AHI output on the Pulse monitor. The combined `dialogue`
profile includes the STT and TTS operators.

For automatic capture, install `dialogue-capture` from the WebRTC stage,
`stt-fbank` from the JVscribe frontend stage and `jvscribe-library` from the
`dialogue-stt` stage. Install `SYS:Voice/jvscribe.ort` and
`SYS:Voice/tokens.txt`, then run `C:voice-dialogue model.gguf --listen`.
Ctrl-C during capture ends that session. In `--speak` mode, `/listen`
captures one turn and `/reset` clears its history. The raw prompt appears
in diagnostics for captured turns. Set the AROS environment variable
`VOICE_PHONEMIZER` to select a different external helper with the same
file interface.

`C:voice-dialogue model.gguf --listen 2` rearms capture automatically
and exits after two completed spoken replies. The optional count limits
successful replies. Silence and rejected transcripts leave the count
unchanged. Run `make check-hosted-x86_64-automatic-dialogue` to exercise
automatic rearm, context continuity and shutdown on the controlled route.

Run `make check-hosted-x86_64-half-duplex` for the opt-in live VO9
control. It stages the existing STT, TTS and frontend targets, builds
the guest controller and checks a Pulse monitor recording.
The host requires PulseAudio client tools, the ALSA Pulse plug-in, Xvfb
and the existing voice fixture dependencies.
[Half-duplex setup](../AI_context/research/2026-12-11-half-duplex-ahi-voice.md)

Run `make check-hosted-x86_64-full-duplex` for the opt-in VO10 control
on the same bench. It adds SpeexDSP, simultaneous AHI capture and render,
an echo-only negative control, and a distinct near-end interruption.
`AROS_TEST_SPEEX_VARIANT` selects `float` or `fixed`.
[Duplex setup and qualification](../AI_context/research/2026-12-11-vo10-barge-in.md)

inference.library keeps llama.cpp quiet except for errors, so a
Workbench client gets no console window. For diagnostics, run
`SetEnv InferenceLlamaLog debug` (or `info`, `warn`) in the guest before
loading a model; llama.cpp then writes its log to the opener's error
stream. `UnSetEnv InferenceLlamaLog` restores the default.

Run `make check-hosted-x86_64-voice-dialogue` for the native Shell
text control. It builds the client and the `language` profile, acquires
the locked GGUF, and verifies model-backed generation, application
history, reset and library expunge in a 320 MiB private guest.

Run `make check-hosted-x86_64-voice-dialogue-ptbr` for the optional
Qwen2.5 dialogue test with Xvfb and a 768 MiB guest. It acquires the
locked official GGUF and exercises a Portuguese two-turn ChatML
dialogue.
[Candidate comparison and measurements](../AI_context/research/2026-12-11-ptbr-dialogue-models.md)
[Demonstrator and limitations](../AI_context/research/2026-12-11-native-voice-demonstrator.md)

The smoke tests cover runtime startup, output checks and selected
lifecycle paths. Longer replay campaigns, live AHI tests, latency and
resource benchmarks retain their separate procedures.
[Hosted component and aggregate results](../AI_context/research/evidence/unified-build/hosted-components.txt)
