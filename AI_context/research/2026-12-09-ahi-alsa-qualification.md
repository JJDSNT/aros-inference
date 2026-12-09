# Extended qualification of hosted AHI ALSA

Scope is ISSUE-0023 only. The original bridge, capture and duplex
commits remain separate on the AROS fork branch ahi-alsa-capture. A
follow-up, c9c9eaf, allows capture when the ALSA playback route cannot
open. It keeps the established mix rate when playback is available.
With no output, opening the AHI control can now succeed and a playback
start reports the failure. This is an observable compatibility change
for callers that treated control allocation as a test of the output.

## Test matrix and fault semantics

- The pending unit-0 read was demonstrably in progress at AbortIO.
  It returned IOERR_ABORTED with 70,560 bytes. A second read on the same
  request completed 17,640 bytes. The guest then replayed the 529,200-byte
  playback regression.
- The missing-output control used asym with a deliberately nonexistent
  playback PCM and Pulse capture. The updated driver completed both
  hook cycles and CMD_READ with signal. CMD_WRITE returned error 5 with
  zero bytes. This is an unavailable route test, independent of physical
  device removal.
- Native AHI accepted 8,000, 11,025, 22,050, 44,100, 48,000 and 96,000 Hz
  on the WSLg route. Each actual mix rate matched the request. Capture
  succeeded with native-endian S16 stereo as required by AHI. The host
  bridge also exercised mono, periods from 80 to 960 frames, and
  accepted buffers from 320 to 3,840 frames. Three-channel and
  buffer-shorter-than-period requests were rejected. Formats beyond
  the S16 boundary were outside this implementation. The ALSA null and
  file routes passed host transfer controls. These unpaced routes cannot
  stand in for a sound device for XRUN or clock tests.
- A real two-second read pause on the Pulse plugin increased availability
  to 1,919 frames on a 1,920-frame buffer. Subsequent reads resumed and
  no EPIPE was observed. This WSL2 kernel has neither /dev/snd nor
  snd-aloop. Injected bridge coverage from the first increment still
  applies, and real hardware XRUN remains unqualified.

## Compatibility and advertising gates

The sampler still provides AHIST_S16S, frame counts and alternating
buffers. CMD_READ uses the existing AHI unit and abort paths. The
playback regression uses the existing unit and counts completed bytes.
Leave record and full-duplex advertisement disabled here. Record
needs a usable selected input configuration and tested opening, abort,
recovery and close semantics. Full duplex additionally needs usable
simultaneous endpoints, tested independent stop and recovery, explicit
clock provenance and bounded behavior after either direction fails.
A shared WSLg monitor can verify digital delivery timing and sustained
operation. It cannot establish physical microphone-to-speaker latency
or drift between independent hardware clocks.

For upstream review, keep the bridge API, AHI driver and duplex
transition commits distinct. Keep failure fixes separately reviewable.
This evidence covers hosted x86_64 and WSLg ALSA/PulseAudio. It does not
qualify native Linux hardware, other host architectures, PipeWire, or
hot unplug at a physical device. The AROS fork remains the only
destination for driver changes.

## Transport loss, bounded cleanup and reopen

The local Pulse relay in tests/voice/ahi_pulse_cut.py closed only the
test guest's established socket transports while streams were active.
It forwarded subsequent connections to the same WSLg server.
Capture-only stopped delivering data after the cut and ended
cleanly. The unrepaired duplex build timed out at 18 seconds after
reaching its stop sequence. Playback could stay in the inner
availability loop on a negative ALSA return, and a negative write
could feed frame and pointer arithmetic.

Follow-up cea76318d6 checks stop inside the playback buffer loops,
handles retries without changing the frame cursor, and closes the failed
PCM before acknowledging stop. On the same transport cut, capture and
playback stopped successfully. A second duplex start on the same AHI
control delivered 90 valid capture blocks. The final PCM output
regression returned 529,200 bytes. The RDPSink monitor recovered the
440 Hz tone in 31 windows per channel with the same peak as the
initial baseline. The relay test covers server connection loss, with
physical device removal and the fate of a unit-level pending write on
loss still open.

## Endurance and timing evidence

- A 60-second RDPSource capture delivered 2,964 valid blocks, with zero
  callbacks after stop. The first callback arrived after 740 ms on this
  cold route. The 20 restart cycles returned in 24–50 ms in the
  measured guest clock, with no post-stop callbacks.
- The 60-second duplex digital loopback used RDPSink.monitor for
  capture. It delivered 3,004 valid blocks over 60,049 ms between
  the first and last callbacks. The ideal interval for 3,003 steps
  of 20 ms is 60,060 ms. This measures delivered frame cadence
  relative to the guest monotonic clock. The monitor and sink share
  the server timing path, so the 11 ms difference does not estimate
  independent ADC/DAC drift.
- The native low-level app observed the first loopback signal in
  98 ms from the tone request. The separate Linux aplay-to-parec
  control observed 28–39 ms over three launches. The measurement
  boundaries differ and include Pulse buffering and delivery.
  Their difference cannot be attributed to the driver alone.
- After the first AHI control was freed, guest AvailMem stayed at
  264,759,008 bytes across 20 full reopens, 4,096 bytes below the
  pre-test snapshot. The observed callback stack margin was
  130,504 bytes; this is a point sample on the worker stack.
  The final playback host control held 32 descriptors and three
  threads in active guest samples, with about 13.6 MiB sampled
  resident memory. These are scoped observations, not an allocation
  trace or whole-stack high-water measurement.

The stock ScanAudioModes and HardDiskRecord examples depend on the
advertised mode attributes. AHI unit initialization caches full duplex
for its read/write gate. Keep the flags off until a route-specific
capability policy is qualified and the ordinary unit-level paths
pass failure, abort and progress tests. The fallback retains the
legacy native-endian stereo capture layout. The changed output
failure timing should be reviewed against playback consumers before
upstream submission.

[Raw logs and controls](evidence/ahi-alsa-qualification/)
