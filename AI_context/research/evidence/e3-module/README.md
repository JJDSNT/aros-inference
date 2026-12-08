# E3 disk module lifetime checkpoint

The private mailbox abandonment probe starts a client process that takes a
terminal event without replying and exits after a second submission. A
worker identifies its owner by the Exec task ID, observes departure after
backend quiescence, drains the passive ports and recovers both slots.
Neither port has a signal target. The guest printed
`E3 ORPHAN RECEIPTS PASS`.

The disk-loaded v3 context exposes the experimental create/close lifecycle.
Each context obtains a real module open before spawning the worker. The
worker disposes context storage before returning to DOS. On pinned x86_64,
the DOS exit callback tail-jumps to the Exec CloseLibrary vector, leaving
the DOS return address on the stack. It can therefore drop the final module
reference even when the client is already gone. The assembly depends on the
pinned x86_64 Exec vector layout and non-SMP hosted target. Other targets
reject context creation in this checkpoint.

The library client tested four simultaneous contexts, rejection at the cap,
deferred removal, orderly join and expunge. A separate client closed its
ordinary `OpenLibrary` reference and exited without closing its context.
The observer requested removal before that exit. The worker's own reference
kept the module listed, then DOS dropped it and expunge completed. Both pass
markers appear in `context.log`. Abandoned ordinary client opens and
external task removal during a library entry are outside this evidence.

Build with [the pinned SDK](../../../../docs/build-e2.md) and install the
staged library in a persistent guest copy. For the disk test, compile
`tests/e3/context.c` against the staged SDK into `.e3-work/guest/C/e3context`.
For the private test compile `tests/e3/orphan.c` with
`src/async/{worker,mailbox,requests}.c` into `.e3-work/guest/C/e3orphan`.
Run each in a separate boot with `tests/e3/run_hosted.py`, supplying
`'FailAt 21' 'C:Stack 131072'` and the corresponding `C:` command.
Check the pass markers. Neither test submits real backend operations to v3.
