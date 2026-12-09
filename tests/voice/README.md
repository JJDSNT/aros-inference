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
  python3 tests/voice/aec_replay.py /tmp/voice-aec.so
```

For the fixed-point variant, configure a fresh extraction with the additional
`--enable-fixed-point` option. The bench exits nonzero when the quality
criteria fail and reports numerical results separately from lifecycle checks.
