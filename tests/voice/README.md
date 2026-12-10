# Initial voice replay and native speech probes

Host reference requires Python 3, a C compiler and Flite v2.2 shared libraries with kal16 and slt voices. Run from the repository root. The host harness synthesizes a fixed English phrase and defaults to temporary audio files.

```sh
cc -std=c11 -Wall -Wextra -Werror -pedantic -Isrc/voice \
  tests/voice/replay.c src/voice/energy_vad.c src/voice/endpoint.c -o /tmp/voice-replay
/tmp/voice-replay --check
python3 tests/voice/flite_replay.py kal16 /tmp/voice-replay
python3 tests/voice/flite_replay.py slt /tmp/voice-replay --pcm-output /tmp/voice.pcm
```

For the sanitizer build add `-g -fsanitize=address,undefined -no-pie`. LeakSanitizer needs an environment that permits its tracing. Replay takes raw mono PCM16LE at 16 kHz in complete 320-sample frames. `onset` and `end` report the index of the decision frame, including the VAD hangover for an end event.

For hosted testing, set `voice_guest` to a writable copy of the qualified x86_64 image and `voice_cc` to the matching cross toolchain. The hosted runner modifies Startup-Sequence in that copy.

```sh
"$voice_cc" --sysroot="$voice_guest/Developer" -std=gnu11 -O2 -Wall -Wextra -Werror \
  -Isrc/voice tests/voice/replay.c src/voice/energy_vad.c src/voice/endpoint.c -o "$voice_guest/C/voice-replay"
"$voice_cc" --sysroot="$voice_guest/Developer" -std=gnu11 -O2 -Wall -Wextra -Werror \
  tests/voice/speech_probe.c -o "$voice_guest/C/speech-probe"
cp /tmp/voice.pcm "$voice_guest/voice.pcm"
python3 tests/e3/run_hosted.py --timeout 20 "$voice_guest" /tmp/voice-boot.log \
  'FailAt 21' 'C:voice-replay >SYS:voice-check.log --check' \
  'C:voice-replay >SYS:voice-replay.log energy-v1 SYS:voice.pcm' \
  'C:speech-probe >SYS:speech-query.log'
```

Compare the replay output in the guest with the host event lines and sample count. The query should report the narrator engine and en-US. The probe also supports an explicit `--speak` run on a guest with working audio output. The optional write attempt has its own bounded boot and evidence. [Audit and known limits](../../AI_context/research/2026-12-09-voice-vo0.md)

## Paired AEC replay

Use the Flite host dependency above and an extracted SpeexDSP 1.2.1 release
tarball with SHA-256
`8c777343e4a6399569c72abc38a95b24db56882c83dbdb6c6424a5f4aeb54d3d`.
Set `speex_tree` to the absolute path of that extracted directory. The host
bench links dynamically to the local SpeexDSP build.

```sh
(cd "$speex_tree" && ./configure --disable-examples --disable-static && make)
speex_lib="$speex_tree/libspeexdsp/.libs"
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -fPIC -shared \
  -I"$speex_tree/include" src/voice/speex_aec.c \
  -L"$speex_lib" -lspeexdsp -o /tmp/voice-aec.so
LD_LIBRARY_PATH="$speex_lib" PYTHONDONTWRITEBYTECODE=1 \
  python3 tests/voice/aec_replay.py --adapter /tmp/voice-aec.so
```

For the fixed-point variant, configure a fresh extraction with the additional
`--enable-fixed-point` option. The bench exits nonzero when the quality
criteria fail and reports numerical results separately from lifecycle checks.

Add `--export <directory>` to save capture, render and clean near-end inputs
for comparison. Evaluate an engine output of the same length with
`aec_replay.py --processed <file>`. Rebuild SpeexDSP for native replay with
the matched AROS GCC/Developer SDK, using `--host=x86_64-aros --disable-shared
--disable-examples`, an explicit `CC` containing the compiler and sysroot,
and `CFLAGS="-O2 -Wa,-mrelax-relocations=no"`. Build each numeric variant in
its own source tree. Compile `aec_native.c` and `src/voice/speex_aec.c` against
the generated SpeexDSP include directory and link the resulting CLI with
`libspeexdsp.a -lm`. Run each binary in a writable guest against
`SYS:capture.pcm SYS:render.pcm SYS:result.pcm`, with a bounded hosted boot.
The CLI reports task CPU, wall time around engine calls, system free memory
and a stack watermark on a 64 KiB alternate stack.

For AEC3, build WebRTC Audio Processing 1.3 from its release archive
(SHA-256 `2365e93e778d7b61b5d6e02d21c47d97222e9c7deff9e1d0838ad6ec2e86f1b9`)
with Meson `--buildtype=release -Ddefault_library=static`. Compile
`aec3_host.cpp` as C++17 with the source `webrtc` include path,
`-DWEBRTC_POSIX`, and the APM archive followed by
`pkg-config --static --libs absl_base absl_flags absl_strings
absl_synchronization absl_bad_optional_access`, `-pthread -lrt`.
Use the installed Abseil include path or pass it explicitly. Invoke the
binary with capture, render and output PCM paths. To calibrate latency,
run again with clean near-end capture and an equal-length zero render.
Pass that output to the scorer with `--near-only`. The scorer also retains
the original unaligned acceptance result. The independent WebRTC GMM VAD
probe links `webrtc_vad_host.c` and `src/voice/endpoint.c` to the same archive and accepts one
20 ms-framed replay file, such as the padded slt fixture.

`python3 tests/voice/onnx_inventory.py <model.onnx>` uses the Python ONNX
package to report an artifact digest, tensors and operators without executing
the graph or loading external weights.

## Native AEC3 and persistent workspace

Use `.voice-work/inputs` for pinned archives and weights, `.voice-work/host`
for reference environments and audio, `.voice-work/native` for the matching
Developer SDK guest copy and builds, and `.voice-work/logs` for raw local
diagnostics. Git ignores this directory. Publish compact evidence and source
in the repository. On a fresh workspace use the build script to regenerate
absolute-path-dependent caches.

With Meson, Ninja, CMake and pkg-config on PATH, build the isolated native
client from the WebRTC 1.3 and Abseil 20220623.1 source archives like this:

```sh
sh tests/voice/build-aec3-aros.sh "$voice_cc_prefix" "$voice_guest/Developer" \
  .voice-work/native/aec3-release .voice-work/inputs/aros-abseil-20220623.1.tar.gz \
  .voice-work/inputs/aros-webrtc-apm-1.3.tar.xz
cp .voice-work/native/aec3-release/aec-aec3 "$voice_guest/C/"
```

It checks the release digests and applies the local AROS port patches to the
extracted dependency trees. In the writable guest, run the named engine
binary with capture/render/output PCM paths. Add `--transitions` after the
output path to check rejection and reset detection on the native engine.
Run again with clean `near.pcm` and a zero-padded render file of the same
length for output latency calibration. The same command layout accepts
`--bypass` or `--bypass-unbuffered` in place of `--transitions` for the
resource control.

Use `aec_replay.py --echo-delay-samples <tap> --export <directory>` with the
host adapter to export one case from the delay sweep. Use
`--processed <output> --near-only <calibration-output> --echo-delay-samples
<tap>` to score a native run. The comparison always reports the unaligned
acceptance score and separately reports scores after latency compensation.

The native ncnn probe can be linked as a standalone C++17 client with the
same archive and headers produced by the E1 build. Include
`ncnn-20250503/src` and the generated `backend/src`, and link
`backend/src/libncnn.a` with `-Wa,-mrelax-relocations=no`. It exercises the
shape-dependent pooling operator independently of the public loader.

The coexistence probe uses the E5-qualified inference.library and matching
SDK clients, the pinned E2 LIF and E4 GGUF artifacts, and
`language_load.c` and `timed_command.c` compiled with matching headers.
Run AEC3 on the paired capture/render files concatenated 12 times. The
language client verifies the existing v4 16-token reference. The timed
wrapper can wait for a new nonempty output file before starting the SNN
command. Confirm timestamp overlap and compare AEC3 output against the
same replay without other work before recording a coexistence result.

## Functional neural host probes

Create a Python 3.11 environment in `.voice-work/host` with
`piper-tts==1.3.0`, `onnxruntime==1.22.1`, `numpy==2.2.6` and, for STT,
`kaldi-native-fbank==1.22.3`. Run the host synthesis and transcription with
the pinned weights, Faber JSON and JVscribe token file:

```sh
python tests/voice/piper_faber_host.py .voice-work/inputs/aros-piper-faber.onnx \
  .voice-work/inputs/aros-piper-faber-config.json --wav-dir .voice-work/host/faber
python tests/voice/jvscribe_host.py .voice-work/inputs/aros-jvscribe.onnx \
  .voice-work/inputs/aros-jvscribe-tokens.txt .voice-work/host/faber/faber-*.wav
```

For Tiny KWS use a separate Python 3.11 environment with
`tflite-runtime==2.14.0` and `numpy==1.26.4`. Select one example model
directory using `python tests/voice/kws_tflite_host.py <model-directory>`.
The model revisions and observed results are in the
[native and host evidence report](../../AI_context/research/2026-12-09-voice-native-increment.md).

## Native neural KWS replay

Build the E4-enabled library with the existing E1 build script and E4
runtime options. Use the matching Developer SDK and generated inference
include directory to compile `kws_aros.c` with `src/voice/mfcc.c`, the
`src/voice` include directory and `-lm`. The independent native client uses
only library vectors for model execution. See the [IFG1 contract](../../docs/fixed-graph-experimental.md).

In the KWS host environment above, install `tflite==2.18.0`. The pinned
Tiny KWS source archive contains the two example model directories. From the
repository root, for each example:

```sh
python tests/graph/tflite_to_ifg.py "$voice_model_dir/model_int8.tflite" "$voice_output/$voice_model.ifg"
python tests/voice/kws_fixture.py "$voice_model_dir" "$voice_output" "$voice_model"
```

Set `voice_output` to a writable directory under `.voice-work/inputs/`.
Use `--verify-frontend <shared-library>` with a host build of
`src/voice/mfcc.c` to check the frontend against NumPy. Stage both IFG1
models and the silence/wake/other PCM fixtures from one example. Run the
native client in a writable hosted guest with `Stack 131072`:

```text
C:voice-kws SYS:hey.ifg SYS:helper.ifg SYS:hey-silence.pcm SYS:hey-wake.pcm SYS:hey-other.pcm 1 --pcm
```

Use 220 batches to reproduce the unpaced workload. Start the SNN diagnostic
through `voice-time` using `graph_start_us=` as the log marker so it begins
after the KWS client starts submitting. Run `voice-language` in a separate
task. A valid coexistence result includes the terminal marker and timing
intervals for all three tasks.

## Independent file-to-file turn

With the pinned model inputs and Python environment above, run:

```sh
python tests/voice/half_duplex_host.py --stt .voice-work/inputs/aros-jvscribe.onnx \
  --tokens .voice-work/inputs/aros-jvscribe-tokens.txt --tts .voice-work/inputs/aros-piper-faber.onnx \
  --tts-config .voice-work/inputs/aros-piper-faber-config.json \
  .voice-work/host/aros-piper-audio/faber-1.wav .voice-work/host/half-duplex-reply.wav
```

This prototype finishes file transcription before synthesis starts. It uses
a deterministic reply, with no microphones, playback devices, KWS or agents.

## Timing and trained operator probes

Build with `INFERENCE_TRACE_REQUESTS=1` for the diagnostic library. Use
`--pcm-paced` for one 120 ms window per deadline and `--pcm-sync` for
an isolated synchronous CPU baseline. Collect `INFTRACE` rows after each
context closes. Run `python tests/voice/kws_trace.py` with the raw logs
to calculate latency distributions and queue depth.

Compile `ahi_caps.c` with the matched AROS SDK and query it without
opening a recording stream. Use the shared endpoint policy to build both
VAD probes. For echo path changes, pass `--path-change` to
`aec_replay.py` and select each shared engine explicitly.

Use `onnx_native_fixtures.py` with ONNX and the pinned model assets to
extract typed trained operations for `onnx_native_probe.c`. The fixtures
and model packages can stay in `.voice-work/`. The
[timing and operator report](../../AI_context/research/2026-12-09-voice-latency.md)
links the pinned KWS corpus and the native and host outputs.

### Live AHI endpoint probe

For the native WebRTC probe, link `ahi_pcm_input.c` alongside
`webrtc_vad_host.c`, `src/voice/endpoint.c` and the WebRTC common audio
archive. Use the matched hosted SDK and the capture-capable ALSA driver
from AROS PR #2620. The AROS command accepts `--ahi <seconds> [--gap]`.
With `--gap`, the sampler discards its 121st block to exercise sample
position discontinuity. Pick a captured speech interval covering that
point, followed by silence. The existing PCM filename form and its
optional `--gap` argument still select replay.

Use the process-local Pulse monitor ALSA config for a controlled voice
signal, or the Pulse default for RDPSource. Release validation must
distinguish these routes. See the
[AHI/VAD evidence](../../AI_context/research/2026-12-09-ahi-vad.md).

### Neural KWS from AHI

Build `kws_ahi.c` with `ahi_pcm_input.c` and `src/voice/mfcc.c`,
the matched hosted SDK, inference includes and `-lm`. Stage the two
qualified IFG1 files and inference.library. Run
`C:kws-ahi SYS:hey.ifg SYS:helper.ifg 16 --gap` with the capture-capable
ALSA driver from PR #2620. The diagnostic option drops one 20 ms block.
Use the Pulse monitor route and play the documented control WAV from
the host when the guest prints `start=0`. The original `voice-kws`
replay client remains the reference.
[Control inputs and results](../../AI_context/research/2026-12-09-kws-ahi.md)
