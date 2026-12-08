# ISSUE-0021 — E5 consolidation and optional consumer integration

Status: closed following maintainer acceptance on 2026-12-08.
Acceptance covers the documented hosted x86_64 profile, standalone
inference, optional agent composition and the two failure controls.

The nested ncnn/SNN trap came from the example client's incompatible AROS
startup layout. Matched clients passed the nested control. The second
Workbench language Session reached the pre-existing memory admission guard
at 256 MiB and passed at 320 MiB. Existing qualification limits remain open.
[Investigation and evidence](../../docs/e5-failure-investigation.md)

E4 is accepted. aros-agents D4 was accepted at `4e9bdb9` in the
documented hosted loopback profile. E5 consolidates the existing inference
profiles and qualifies a bounded native reference agent path while retaining
standalone inference operation.

The completion criteria were a reproducible pinned artifact baseline, native
standalone and optional integration evidence, lifecycle and cancellation
checks, documented resource observations and disposition of confirmed gaps.
The ABI remains experimental. Delivery boundaries and outstanding
qualification limits remain in effect. [E5 implementation proposal](../../docs/e5-proposal.md) ·
[ISSUE-0006 optional consumer scope](ISSUE-0006.md)

[E5 native results and remaining limits](../../docs/e5-qualification.md)
