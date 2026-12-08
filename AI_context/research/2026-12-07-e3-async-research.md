# E3 source audit and hosted preflight

## Source findings

| Source and pin | Design consequence |
|---|---|
| AROS `cf305037adbc34dbe47cc1777f2a560eda58232d` `rom/exec/{putmsg,getmsg,waitport,replymsg,wait}.c` | Exec queues pointers to shared envelopes. WaitPort observes a head without removing it. GetMsg removes it. ReplyMsg hands the same envelope back to the reply port. A signal is a wake-up and may arrive without a message. Drain the port. Keep the port, signal owner and envelope alive for their whole handoff. Avoid clearing a signal between an unprotected emptiness check and the wait. |
| Same AROS pin `rom/exec/{closelibrary,remlibrary,childwait,childfree}.c`, `compiler/autoinit/functions.c` | Close and removal can run under Forbid and Wait breaks Forbid while sleeping. AROS's generated lifecycle can refuse expunge through the expunge hook and remember it via LIBF_DELEXP. Reserves/holds must be checked without blocking there. Use the child exit/reap protocol from ordinary caller context to establish that worker code is no longer running. |
| aros-mcp `63b2f132cf3ebb70a7c63c28c56b7117a96343cb` `docs/{engineering-patterns,operation-lifecycle,mcp-library}.md` and `src/lib/{mcplib,mcplib_life}.c` | Reuse ideas about separate open/hold counts, exactly one outcome, generations, coalesced signals, owned worker contexts, abandonment and late receipts. Keep terminal outcome and quiescence distinct. For E3, external completion publication follows quiescence to reduce the lifetime surface for tensor clients. A timed-out wait is separate. Do not adopt the network/transport state or assume a provider-specific exit technique works on SMP. No code, headers or dependency imported from aros-mcp. |
| inference E2 `386bbedad1fe72faaf773108a4d16e46fbce6436` `src/inference.cpp` | E1 and E2 validate public operations in the caller task. There is a library-wide backend execution semaphore and Session-to-Model retention. SNN mutates its Session in place. Split public authorization, scheduler bookkeeping and backend dispatch. Preserve synchronous caller context and behavior, and preserve whole-batch adaptive effects until a separate checkpoint/rollback capability is validated. |

AROS is referenced by source and locally available SDK. aros-mcp declares MIT and is consulted as architectural evidence. The standalone probe is original MIT project code. The proof requires no accelerator firmware or network service.

## Executed hosted preflight

Hypothesis: the native Exec envelope and child lifecycle mechanisms support dispatch, cooperative cancellation signaling and acknowledged events with independent task ownership. Pass criteria: the worker drains two commands queued before its gate opens, delivers a running event that is acknowledged, completes the second command while still owning the first, then returns the first only after receiving a cancellation signal. The client joins and reaps the worker and finds both ports drained. The probe passed in the pinned hosted x86_64 image.

The probe uses an explicitly synchronized sequence. It does not arbitrate all possible cancel/commit races, call inference backends, stress SMP ordering or exercise expunge of a loaded async inference module. E1/E2 results remain valid and were not repeated. See [raw output and reproduction](evidence/e3-preflight/README.md).

## Recommendation

Adopt shared synchronous/asynchronous dispatch with a bounded opt-in client execution context, copied async buffers, terminal publication after proven backend quiescence, and native message receipt. Keep a single operation in flight per Session and preserve the existing backend serialization initially. Prototype busy/backpressure/cancel state transitions and the module hold protocol before adding public vectors. The [contract](../../docs/e3-async-proposal.md) lists the lifetime rules, adaptive commit behavior and acceptance cases awaiting review.
