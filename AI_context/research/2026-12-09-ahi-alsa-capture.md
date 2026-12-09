# AHI ALSA capture investigation

This track uses AROS revision cf305037adbc34dbe47cc1777f2a560eda58232d
and the matching hosted x86_64 image and SDK. It belongs to AHI, with
a future upstream change set independent of inference.library and its
voice capabilities. See the [WSLg environment control](2026-12-09-voice-wslg-ahi.md).

## Source audit

| Source in workbench/devs/AHI | Current behavior and implications |
| --- | --- |
| Drivers/Alsa/alsa-main.c and DriverData.h | Allocate one playback handle and install the player task. Start and stop manage playback buffers. The record start branch returns AHIE_UNKNOWN, record stop does nothing, and AHIDB_Record returns FALSE. AllocAudio currently requires playback to open even before the requested directions are known. For record-only operation, separate mode allocation and rate validation from direction acquisition, with playback regression coverage for any change in when errors are reported. |
| Drivers/Alsa/alsa-bridge/alsa.c and alsa_hostlib.* | Resolve libasound symbols and open the configured ALSA default for playback. The mixer is separate. PCM configuration requests interleaved stereo S16_LE, a nearby rate and 2048 buffer frames. The function must eventually check all negotiation results and report accepted parameters. Preserve its host signal masking around calls that may create plugin threads. |
| Drivers/Alsa/alsa-playslave.c | A guest slave invokes player/mixer hooks and sends partial writes, prepares after an XRUN and acknowledges shutdown via signals. Use the ownership and acknowledgement pattern for capture. Bound the wait so blocked host I/O cannot strand a guest stop. |
| Device/audioctrl.c, Device/device.c and Include/C/devices/ahi.h | The capture path uses an AHIRecordMessage through ahiac_SamplerFunc. The message has sample type, pointer and length in **frames**. AHIST_S16S uses four bytes per frame. The buffer lasts until the next callback. The application hook must obey interrupt restrictions and return NULL. Qualify both the hook and ordinary ahi.device read requests. |
| Device/modeinfo.c | AHIDB_Record and AHIDB_FullDuplex default to FALSE when absent. Capability and limits must reflect the selected mode and configured endpoints. |
| Drivers/Filesave/filesave-recslave.c and filesave-main.c | Independent recording task with a start acknowledgement, synthetic stereo recording blocks, hook delivery and exit acknowledgement. Useful as a lifecycle reference. Its timer and file source cannot model ALSA device clocks. |
| Drivers/HDAudio/main.c and interrupt.c | Record and duplex depend on ADC presence. The record path uses separate input DMA buffers and hands stereo frame blocks to the sampler hook. Useful for capability and ownership semantics. Confirm ALSA duplex by opening and running both endpoints, since plugin routes need not share a device or clock. |

## Proposed split

**ALSA bridge.** Add a direction-aware PCM open with independent playback
and capture handles. Keep the mixer optional for PCM operation. Validate
access, format, channels, requested and actual rate, period, buffer frames
and software thresholds, then return the actual configuration and typed
status. Add interleaved reads, availability and a bounded wait using tested
nonblocking/poll semantics. Keep open and negotiation outside IRQ context,
and validate the host signal-mask boundary with both the Pulse plugin and
a native device. ALSA reports short transfers in frames. Account only
for transferred frames and retry EAGAIN when ready. Recover EPIPE per
direction and treat ESTRPIPE, interruption and device removal as distinct
states. Bound recovery retries. Propagate failure and preserve the working
direction when it can remain valid. [ALSA PCM reference](https://www.alsa-project.org/alsa-doc/alsa-lib/pcm.html)

**AHI driver.** Start with capture at the AHI mix rate in native-endian
S16 stereo. Use a tested ALSA plug conversion or explicit bounded mono
duplication and endian conversion if needed. Reject unavailable rates
until conversion has been verified. Keep ALSA periods independent of
AHI callback block sizes. Use preallocated buffers and assemble short reads
before publishing a complete block. Keep the last published block valid
until the next callback. Set recording attributes and maximum block
sizes from the tested mode. Leave existing playback configuration,
mixing and volume behavior in place for playback-only users.

For duplex, maintain separate direction state and handle ownership. Stage
both starts before exposing a new joint start, unwind any direction started
by the failed request, and preserve previously active playback during an
unsuccessful request to add capture. Test both start orders and stop-one
transitions. Run callbacks only from a guest context with the expected
AHI restrictions, without host locks or allocations held across callbacks.

**Timing and gaps.** Track transferred frame counters per direction.
Probe ALSA monotonic status timestamps, availability and delay for each
backend. Report clock provenance and estimate startup offset and
long-run drift. A timestamp at the callback is a delivery time. Nominally
equal rates do not establish a shared clock. Treat linked starts or
hardware synchrony as capabilities to verify. Use bounded queue depths
and report dropped frames or discontinuities in private diagnostics.
After an overrun, discard partial pre-gap data before publishing the next
block. AHIRecordMessage has no gap timestamp or clock field. Additional
public metadata requires a separate ABI discussion once the need is
demonstrated. [ALSA timing reference](https://www.kernel.org/doc/html/latest/sound/designs/timestamping.html)

**Stop and cleanup.** Signal stop, wake the bounded wait, prevent new
callback delivery and wait for worker acknowledgement. The I/O owner
drops and closes its stream. Free buffers and unload host symbols only
after callbacks and workers have exited. Preserve normal playback
completion. Qualify abort during empty/full waits, XRUN recovery,
failed open/prepare, repeated start/stop and removal. Prevent a failed
capture open or absent source from affecting playback-only sessions.

## Incremental upstream roadmap

1. **Baseline.** Record successful AHI playback on WSLg using an observable
   sink, with matched SDK and image. Qualify capture and duplex independently
   in Linux. Use a direct AHI client and a deterministic tone.
2. **Bridge proof.** In an authorized AROS development branch, test the
   direction-aware ALSA bridge and parameter results using Pulse and a
   hardware or snd-aloop control. Compare captured frames against a known
   signal. Exercise short reads, overruns, suspend and cancellation with
   bounded waits. Preserve existing playback behavior and benchmark it.
3. **AHI capture.** Wire record-only start and stop, sampler callbacks
   and ahi.device reads. Verify frame counts, sample layout, buffer
   lifetime, read abort and leak-free retries. Advertise capture for
   verified configurations and preserve playback with no input present.
4. **AHI duplex.** Qualify both start orders and simultaneous delivery,
   independent stop, forced XRUNs, bounded queues and drift over an
   extended run. Test 44.1 and 48 kHz where supported, with explicit
   rejection of incompatible settings. Advertise duplex only after
   those gates. Record untested host architectures and route types.
5. **Upstream review.** Submit bridge changes and AHI integration as
   separately reviewable commits in the AROS tree. Include AHI client,
   repeatable configuration, logs and playback regression cases.
   Keep feature use and qualification in the voice project separate.

The discovery phase makes no AROS source changes. The voice track uses
offline replay of Linux recordings while AHI capture is being investigated.

## Executed playback and replay

- The existing Play command failed to open the WAV DataType in this
  minimal startup. The direct ahi.device test bypassed DataTypes.
  Build tests/voice/ahi_playback.c with the matched SDK. Pass a
  three-second native-endian stereo S16 PCM file at 44.1 kHz, with
  a 440 Hz test tone of amplitude 400. The app sent 529,200 bytes to
  unit 0 successfully using CMD_WRITE. With ALSA_CONFIG_PATH set to
  the WSLg experiment config, pactl showed stereo streams at 44.1 kHz
  on RDPSink. Record the sink monitor with
  `parec -d RDPSink.monitor --format=s16le --rate=44100 --channels=2`.
  In 100 ms windows the measured 440 Hz component peaked at 399.05 on
  both channels and exceeded 100 for 31 windows per channel. This
  verifies playback through the server sink. Acoustic speaker output
  and other host backends are outside the result.
  [AHI I/O](evidence/ahi-alsa/ahi-io.log) ·
  [Pulse streams](evidence/ahi-alsa/ahi-io-streams.log) ·
  [Monitor measurement](evidence/ahi-alsa/monitor.log)
- For voice replay, FFmpeg resampled the four-second Linux duplex capture
  to mono 16 kHz S16, with 500 ms of silence before and 1 s after it.
  The existing native WebRTC endpoint probe processed all 275 frames
  with zero preroll hits. With a gap at frame 60, endpoint state reset
  and a new onset arrived at frame 61. This is a transport and recovery
  control using one unlabelled recording, with no inference about VAD
  accuracy. Audio files remain in .voice-work.
  [Replay](evidence/ahi-alsa/wslg-vad.log) ·
  [Gap replay](evidence/ahi-alsa/wslg-vad-gap.log)
