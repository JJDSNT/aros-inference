# Initial voice replay and native speech probes

Host reference requires Python 3, a C compiler and Flite v2.2 shared libraries with kal16 and slt voices. Run from the repository root. The host harness synthesizes a fixed English phrase and defaults to temporary audio files.

```sh
cc -std=c11 -Wall -Wextra -Werror -pedantic -Isrc/voice \
  tests/voice/replay.c src/voice/energy_vad.c -o /tmp/voice-replay
/tmp/voice-replay --check
python3 tests/voice/flite_replay.py kal16 /tmp/voice-replay
python3 tests/voice/flite_replay.py slt /tmp/voice-replay --pcm-output /tmp/voice.pcm
```

For the sanitizer build add `-g -fsanitize=address,undefined -no-pie`. LeakSanitizer needs an environment that permits its tracing. Replay takes raw mono PCM16LE at 16 kHz in complete 320-sample frames. `onset` and `end` report the index of the decision frame, including the VAD hangover for an end event.

For hosted testing, set `voice_guest` to a writable copy of the qualified x86_64 image and `voice_cc` to the matching cross toolchain. The hosted runner modifies Startup-Sequence in that copy.

```sh
"$voice_cc" --sysroot="$voice_guest/Developer" -std=gnu11 -O2 -Wall -Wextra -Werror \
  -Isrc/voice tests/voice/replay.c src/voice/energy_vad.c -o "$voice_guest/C/voice-replay"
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
probe links `webrtc_vad_host.c` to the same archive and accepts one
20 ms-framed replay file, such as the padded slt fixture.

`python3 tests/voice/onnx_inventory.py <model.onnx>` uses the Python ONNX
package to report an artifact digest, tensors and operators without executing
the graph or loading external weights.
