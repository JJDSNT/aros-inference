# Exec_43_RemHead control and dispatch acceptance

The original E2 library, rebuilt from 0903469, had the accepted binary SHA-256
`9173caf464db49bd7378196ba3ccc105f2603e4d0e6927ec3fa643970fb98ede`.
With the same image, SDK, fixtures and startup sequence as the
[failed dispatch probe](../e3-dispatch-probe/README.md), it trapped at
`Exec_43_RemHead+3` in the nested `C:inferencetest`. The fault recurs
without changes to library dispatch. Both runners stopped on the first trap.

On this SDK, the fault's list argument was at task address +352, matching
`Process.pr_MsgPort.mp_MsgList` as measured by `tests/e3/dos_nested.c`.
`RemHead` dereferences the list head at that instruction and the guest
reported a null head register. This identifies the list involved. The
earlier write that left the head invalid has not been identified.

The minimal launcher ran a plain nested C command and then the ncnn client
through `SystemTagList`, without any SNN session or prior E1 lifecycle
test. Both children returned zero. Booting directly into `snntest --coexist`
also passed for the original E2 binary and the common-dispatch variant.
The common-dispatch SNN client completed temporal, adaptive, reset,
persistence and session-isolation checks. Its nested ncnn client matched
all 20 original reference logits. The prior dispatch probe had already
completed standalone E1 lifecycle and parity before the joint fault.

Use the [pinned build and fixtures](../../../../docs/build-e2.md) and
`scripts/verify-e1.py --snn-only` with a separate persistent guest and
output directory for coexistence. Without a preceding E1 lifecycle run in
that boot, the targeted run retains the actual nested coexistence check.
The original combined sequence remains available for diagnosis. No AROS
source or binary was modified.

## E5 follow-up

The earlier +352 identification came from the client's compiled layout.
The running image's message list was observed at +224. The archived
child's linked startup used +352, and an image-matched rebuild passed
the nested control. The original captures remain historical evidence.
[Paired controls and startup offsets](../../../../docs/e5-failure-investigation.md)
