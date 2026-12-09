# ISSUE-0023 — ALSA capture and duplex in AROS hosted AHI

Status: implementation and qualification open. The AROS fork has separate
bridge, capture-only and experimental duplex commits. Hosted x86_64
capture callbacks, CMD_READ, basic duplex direction transitions and
playback regression passed on WSLg. Record and full-duplex advertisement
remain disabled.

Complete device-level abort, real XRUN and removal qualification,
playback-absent capture, rate coverage and duplex latency/drift controls
before reviewing capability advertisement and eventual upstream submission.

[Architecture and roadmap](../research/2026-12-09-ahi-alsa-capture.md) ·
[Implementation and evidence](../research/2026-12-09-ahi-alsa-implementation.md)
