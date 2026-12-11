# VO9 · Controlled native half-duplex turn

A guest-side controller owns one turn. It records a bounded 16 kHz
mono buffer through the qualified AHI sampler, checks sample positions
and closes capture before starting JVscribe. It reuses native
Kaldi-native-fbank, the STT client and the TTS client. The exact
recognized phrase selects its response. Piper renders the response to
22,050 Hz signed PCM, then AHI unit 0 writes the entire buffer and
closes. The controller explicitly keeps playback after capture
quiescence. A replay of silence returns before model load or playback.

The guest runs the existing reduced profiles sequentially. Each client
releases its Model and Session and confirms library expunge. The
controller stages the next profile's module under the same library name
in the private guest only. The existing profiles and inference ABI
remain unchanged. The test supplies the reply's phoneme IDs in advance
for the known transcript “olá mundo”. Native recognizer output selects
the fixed echo reply “Você disse: olá mundo.” No language model is
required for this control.

## Executed results

- Live AHI delivered 200 callbacks. The owner consumed 63,680 samples at
  16 kHz before closing capture. There were zero dropped or invalid
  blocks and zero callbacks after stop. JVscribe returned “olá mundo”.
- The native reply contained 31,232 samples (1.416 s). AHI accepted all
  62,464 bytes and the independent Pulse monitor contained the reply
  with normalized correlation **0.98661**. The native PCM matched the
  Linux duration and measured **91.03 dB** signal-to-error ratio.
- The silence replay skipped recognition, synthesis and playback. Both
  neural profiles confirmed expunge. STT execution took 0.49 s and TTS
  execution was under 0.90 s in the integrated run. Separately loading
  the two models dominated the turn latency.
- The historical AHI device overlay first trapped at Exec RemHead
  when the unit opened. Disassembly showed the previously documented
  `Process` message-port mismatch (0x130 versus 0xb0). The matched device
  shipped with the central image passed with the same kernel and ALSA
  driver. No AROS source change was required.
  [Device layout comparison](evidence/half-duplex-ahi/ahi-device-layout.txt)

The Make test ran against the previously qualified STT and frontend
stages and reused the up-to-date TTS build. [Turn trace and hashes](evidence/half-duplex-ahi/hosted-turn.log)

## Reproduction

Use the central hosted x86_64 application SDK, the corrected kernel from
AROS PR #2659 and the qualified ALSA driver from PR #2620. Use the
`ahi.device` shipped with the central image. Only set
`AROS_TEST_AHI_DEVICE` when supplying another binary built for that
image's SDK and Process layout. Supply a local PulseAudio server with a sink and monitor
and the ALSA Pulse plugin. WSLg defaults to `RDPSink`. Set
`AROS_TEST_PULSE_SINK` for another sink that exposes a `.monitor` source.
The test sets the ALSA route for the guest process and keeps generated
inputs, logs and WAVs in its private work directory.
[Kernel qualification](2026-12-11-jvscribe-inference-library.md) ·
[AHI driver qualification](2026-12-09-ahi-alsa-upstream.md)

```sh
AROS_TEST_KERNEL=/path/to/kernel \
AROS_TEST_AHI_DRIVER=/path/to/alsa.audio \
make check-hosted-x86_64-half-duplex
```

The host injects an existing PCM control over PulseAudio once AHI
capture starts. It records the monitor independently and verifies that
the reply exited the native playback route. The test checks the native
PCM against a Linux Faber reference and checks phase ordering. The
generated response bindings and all model inputs come from the existing
digest-locked fixtures.

This is a bounded single-turn demonstration over the hosted monitor
route. Live microphone timing, multi-turn capture rearm, open-ended
responses, native phonemization and endpointer-driven admission are
separate gates. KWS, agents and echo cancellation are independent.
