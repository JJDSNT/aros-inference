# ISSUE-0023 — ALSA capture and duplex in AROS hosted AHI

Status: qualified for the hosted Linux x86_64 WSLg reference and available
on the AROS fork. The ALSA AHI mode advertises record and full duplex.
The selected host routes are checked at start. Upstream review is open in
[AROS PR #2620](https://github.com/aros-development-team/AROS/pull/2620).

The updated three-commit submission addresses the maintainer review
and passed targeted unit duplex, pending-read abort and retry, playback
and driver-version controls in the existing WSLg bench.
[Review regression](../research/2026-12-09-ahi-alsa-upstream.md#maintainer-review)

Three independent follow-ups were submitted from upstream master at
`46131605b7`. Each rebuilt the native driver and passed a focused
host control and the existing AHI playback smoke check.

- [#2666 · Mixer initialization and cleanup](https://github.com/aros-development-team/AROS/pull/2666)
- [#2664 · Initialization failure when host libc is unavailable](https://github.com/aros-development-team/AROS/pull/2664)
- [#2665 · Output volume scaling guard](https://github.com/aros-development-team/AROS/pull/2665)

[Follow-up evidence](../research/evidence/ahi-alsa-upstream/split-followups.log)

Unit and low-level duplex, read cancellation, pending write cancellation
after transport loss, reopen, real Pulse playback XRUN recovery, playback
regression and endurance passed. Physical hot unplug, hardware capture
overrun and independent ADC/DAC clock measurements are documented
coverage limits for this bench.

[Architecture and roadmap](../research/2026-12-09-ahi-alsa-capture.md) ·
[Implementation](../research/2026-12-09-ahi-alsa-implementation.md) ·
[Extended qualification](../research/2026-12-09-ahi-alsa-qualification.md) ·
[Final qualification](../research/2026-12-09-ahi-alsa-final.md) ·
[Submission and targeted regression](../research/2026-12-09-ahi-alsa-upstream.md)
