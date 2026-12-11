# AHI ALSA upstream submission

[AROS PR #2620](https://github.com/aros-development-team/AROS/pull/2620)
targets master from JJDSNT:ahi-alsa-full-duplex. The new branch is
based on 3c5984d342dcd1c6fe80bd8bc434e9b868dbbc0c. The fork branch
ahi-alsa-capture remains at 2a7d97969f. A path-limited Git comparison
confirmed identical trees for the entire ALSA driver on the original
and submission branches.

| Commit | Change |
| --- | --- |
| e07a631dde | Nonblocking PCM capture bridge and ALSA-side cleanup |
| 972c7f22f4 | AHI capture, worker lifecycle and record capability |
| a0f75549a8 | Independent full-duplex transitions and duplex capability |

## Targeted regression

Rebuilt the upstream ahi.device C sources with the guest's Developer
SDK and linked them with the corresponding generated device stubs and
support objects. Rebuilt the submission driver and installed both in
the existing hosted x86_64 guest for the test. The normal device and
driver files were restored afterward. This is a targeted device and
driver regression on the new source base, rather than a new full
hosted image qualification.

- Four voices stayed occupied while a fifth write completed through
  the silent-player path. The outstanding writers aborted and closed.
- Unit duplex passed in both submission orders. Aborting a partially
  filled read was followed by a complete read on the same request.
- The playback regression wrote 529,200 bytes. The 440 Hz monitor
  amplitude was 399.05 on both channels, with 30 100 ms windows per
  channel above the threshold.
- Cutting the Pulse transport during a write left the request pending.
  AbortIO returned IOERR_ABORTED with 363,384 bytes of AHI progress.
  Reopening completed a new 176,400-byte write.
- The mode advertised record and duplex.

The first relink crashed in Exec AddTail and RemHead before the unit
test completed. The staged compiler originally took headers from a
different hosted build. Its DevProc used offset 0x130 for the process
message port. The actual guest and its original ahi.device use 0xb0.
Recompiling with the guest's matching Developer headers restored the
0xb0 offset and all controls passed without a trap. Reconstructions of
both source revisions with the incompatible SDK reproduced the startup
fault. No AROS source correction was indicated by this incident.

[Targeted evidence](evidence/ahi-alsa-upstream/) ·
[Original qualification](2026-12-09-ahi-alsa-final.md)


## Maintainer review

The revised three-commit submission ends at `30edafea81`. The capture
worker obtains AudioCtrl through NP_UserData and receives
SIGBREAKF_CTRL_C for stop. The separate capture-start handshake was
removed. Mixer setup, libc loading, output-volume guarding and
formatting-only edits were removed from the submission. Version 6.6
and the updated date were verified in the rebuilt driver. Both bridge
header notices were updated to 2026.
[Maintainer review](https://github.com/aros-development-team/AROS/pull/2620#issuecomment-7622290634)

The existing WSLg bench passed unit duplex in both submission orders.
A pending read aborted with partial progress and the next read
completed. Playback wrote all 529,200 expected bytes. The installed
driver reported 6.6. The checks used the matched ahi.device. Prior
transport-loss and soak results refer to the earlier qualified
revision. [Targeted review regression](evidence/ahi-alsa-upstream/review-2620.log)
