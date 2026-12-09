# ISSUE-0023 final qualification

The AROS fork branch ahi-alsa-capture retains the independent capture
bridge, AHI sampler and duplex commits. The supported configuration
qualified here is hosted Linux x86_64, using the WSLg PulseAudio plugin,
native-endian S16 stereo capture and the existing S16 stereo output
contract. Validation used targeted relinks with the pinned hosted SDK
and guest. A fresh full hosted image build was not part of this gate.

## Faults and cleanup

A local relay cut the Pulse transports during a pending 2,116,800-byte
unit-0 CMD_WRITE. The driver stopped producing samples and the unit
did not falsely complete the request. The application found it pending,
used AbortIO and received IOERR_ABORTED with a partial 366,912 bytes.
Closing and reopening the unit then completed a new 176,400-byte write
on the restored transport. The byte count is AHI's progress accounting
and does not certify that every byte reached an acoustic device. The
AHI driver callback contract has no asynchronous per-request transport
error notification. Clients should continue to use bounded waits and
the standard AbortIO, WaitIO and close sequence for cancelled I/O.
[Pending write](evidence/ahi-alsa-final/q-pending-write.log)

The installed Pulse ALSA plugin supports handle_underrun. With it
enabled, withholding playback data produced EPIPE through the real
ALSA API. The host bridge prepared and wrote another 1,024 frames.
Pausing only the hosted guest process during a 12-second write also
produced a native ALSA_Avail XRUN diagnostic, after which the same
CMD_WRITE completed all 2,116,800 bytes. These are playback underrun
results on the actual plugin, without an injected EPIPE return.
A stalled Pulse capture stream did not expose an overrun, as documented
in the previous run. Physical disconnect and independent hardware
clock drift remain uncovered by this bench. The tested socket cut is
the transport failure control. [Host XRUN](evidence/ahi-alsa-final/qualification-real-xrun.log) ·
[Native diagnostic](evidence/ahi-alsa-final/qualification-xrun-native.boot.log) ·
[Native write result](evidence/ahi-alsa-final/q-xrun-native.log)

The final code checks playback parameter negotiation and prepare
failures, releases mixer objects on failed setup, and frees mix buffers
if a player task cannot start. It keeps PCM cleanup with the I/O worker
after a streaming fault. The controlling task waits for the stop
acknowledgement before freeing driver buffers. Reviewed ownership
follows the existing AHI allocate/control/free task pattern and the
matched non-SMP guest. Concurrent ownership changes by callers and
arbitrary misbehaving ALSA plugins are outside the qualification.
No changes to AHI core, request layouts or hook ABI were needed.

## Capabilities and compatibility

The mode now advertises record and full duplex. The flags describe the
driver's support for the mode, not current availability of host routes.
Availability is checked by direction at open/start time. With a
deliberately invalid ALSA input, CMD_READ returned error 5 and playback
completed. With invalid output, CMD_READ succeeded and CMD_WRITE
returned error 5. AHI can therefore expose the mode in enumeration
without binding either direction during the query or requiring an
input for playback. Default-device routing and gain stay with ALSA.
The mode reports one default input and the record block bound for
the active mix rate, 882 stereo frames at 44.1 kHz, for clients that
allocate their buffers using AHIDB_MaxRecordSamples.

The final guest completed ordinary CMD_READ and CMD_WRITE concurrently
in both submission orders. The low-level test also passed both start
orders, combined start and independent stops. The read-abort and
529,200-byte playback controls passed again. These checks cover the
unit's cached full-duplex gate and the low-level buffer-size contract
used by consumers such as HardDiskRecord. The examples were reviewed
in source. They were not each executed.
[Mode](evidence/ahi-alsa-final/q-ready-caps.log) ·
[Unit duplex](evidence/ahi-alsa-final/q-ready-unit.log) ·
[Sampler contract](evidence/ahi-alsa-final/q-ready-low.log)

## Review packaging

The five base commits stay intact on the fork:

| Commit | Review responsibility |
| --- | --- |
| f195cd598a | ALSA host ABI bridge and capture negotiation. |
| ff4739a23f | AHI capture worker, buffers and acknowledgement. |
| 7dd685642a | Duplex composition and independent directions. |
| c9c9eaf85d | Capture with no playback route, including the shift of playback failure to start time. Keep this behavior independently reviewable. |
| cea76318d6 | Playback worker shutdown after transport loss. Retain as a standalone correctness fix. |

The resource and XRUN hardening (515a42cb32) and playback negotiation
(c13e00a) are follow-ups. If upstream requests splitting or rebasing,
keep ALSA bridge review separate from the AHI driver changes and
retain the capability advertisement (2a7d97969f) as the last commit. No pull
request was opened.

The remaining limitations are recorded as coverage boundaries for this
hosted contribution. Direct hardware and PipeWire qualification,
capture overrun on a physical route, physical removal and independent
ADC/DAC clock measurements require another bench.

## Final endurance regression

The advertised build completed 3,003 valid blocks in the 60-second
digital duplex loopback, with no malformed blocks or callbacks
after stop. The active process held 38 descriptors and four threads
in the sampled interval. RSS reached 14,052 KiB after warm-up and
then stayed at that value in the samples. The first digital signal
arrived in 94 ms with the same test boundary as the prior guest
loopback. This is a digital delivery measurement on WSLg, with
time-to-first-signal including guest scheduling and Pulse buffering.
The earlier reopen and capture-only endurance results remain valid
for the unchanged capture worker.
[Soak](evidence/ahi-alsa-final/q-ready-soak.log) ·
[Resources](evidence/ahi-alsa-final/q-ready-resource.log)
