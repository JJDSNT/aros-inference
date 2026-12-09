# ISSUE-0023 — ALSA capture and duplex in AROS hosted AHI

Status: implementation and qualification open. The AROS fork has separate
bridge, capture-only and experimental duplex commits. Hosted x86_64
capture callbacks, CMD_READ, basic duplex direction transitions and
playback regression passed on WSLg. Record and full-duplex advertisement
remain disabled.

Unit read abort, capture without playback, server transport loss and
duplex reopen, the WSLg rate matrix and one-minute endurance controls
passed. WSLg Pulse does not expose a hardware XRUN or independent clocks
in this bench. Physical removal, real XRUN, pending writes on transport
loss, and independent clock/latency qualification remain open.

[Architecture and roadmap](../research/2026-12-09-ahi-alsa-capture.md) ·
[Implementation and evidence](../research/2026-12-09-ahi-alsa-implementation.md)
[Extended qualification](../research/2026-12-09-ahi-alsa-qualification.md)
