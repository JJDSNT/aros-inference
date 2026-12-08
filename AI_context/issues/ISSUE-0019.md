# ISSUE-0019 — E3 asynchronous execution

Status: closed. E3 accepted by the owner on 2026-12-08, including the documented lifetime and serialization limits.

Introduce bounded async submission and native completion while preserving E1 and E2 synchronous behavior through shared dispatch. Validate Request ownership, cancel races, Session ordering, buffer retention, cooperative shutdown and module expunge on hosted x86_64. Preserve task affinity at public boundaries, serialize backend execution conservatively, and design ahead for iterative partial results. No language model, diffusion runtime, accelerator or agent integration is in E3 scope.

- [Experimental contract](../../docs/e3-async-proposal.md)
- [Exec and MCP audit and preflight](../research/2026-12-07-e3-async-research.md)

## Private scheduler checkpoint

`src/async/requests.c` provides bounded entries, byte accounting, per-session FIFO dispatch, generation-based identity, admission rollback, and terminal arbitration. The caller serializes transitions. A running cancellation records intent until the worker finishes. Once the worker crosses the mutable-state boundary, cancellation preserves the backend outcome. Both acknowledgment and handle release are needed to reclaim a terminal entry.

Host assertions passed with AddressSanitizer and UndefinedBehaviorSanitizer. LeakSanitizer could not run under the execution wrapper. These checks exercise transition orderings with simulated interleavings. Native worker concurrency, actual allocation failures, client death recovery and library expunge remain to be validated.

```sh
mkdir -p .e3-work/host
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -g -no-pie src/async/requests.c tests/e3/requests.c \
  -o .e3-work/host/requests
ASAN_OPTIONS=detect_leaks=0 .e3-work/host/requests
```

## Native common-dispatch probe

The [archived probe](../research/evidence/e3-dispatch-probe/README.md) built
successfully. The standalone ncnn client completed with reference parity.
The nested ncnn invocation during SNN coexistence faulted in Exec_43_RemHead.
The runner stopped at the first fault. The original E2 binary reproduces the fault in the joint run. Both versions
pass coexistence in a separate boot. The common dispatcher is now active.
[Controls and reproduction](../research/evidence/e3-dispatch-control/README.md)

The worker policy under consideration is one bounded worker per opted-in
context, serving several sessions. That shares the stack across sessions,
permits independent contexts to progress, and retains the initial global
backend execution gate. True simultaneous kernel execution requires further
AROS CRT validation. The scheduler's lock must stay available during backend
calls. A client-owned signaled port requires a demonstrated client-death
protocol. Evaluate a library-owned polling mailbox as a safe transport for
that case, and prove worker termination and final module-reference ownership
before enabling delayed expunge with live requests.

The [private native worker probe](../research/evidence/e3-worker/README.md)
connected an Exec child process and the private scheduler. A separate task
canceled a CPU-bound synthetic operation while execution held no scheduler
lock. Terminal cancellation, resource acknowledgment and child reap passed.
Next integrate the worker into inference.library with a module hold, copied
backend bindings, and the Message Port completion transport.

The worker's [Message Port receipt probe](../research/evidence/e3-worker/README.md#terminal-receipt-through-exec-message-ports)
passed reservation through reply, then reclaimed the terminal slot. Port
registration and destruction were exercised with a live owner. The
unexpected-death case must be addressed before using this signaled port
design in the disk library.

The [native module checkpoint](../research/evidence/e3-module/README.md)
adds the experimental v3 context lifecycle and validates worker-held module
opens through final expunge. A private passive mailbox probe recovered two
requests after the client exited, including an event checked out by the
client. Next bind copied inputs and results to context submissions and
exercise real backends. Track abnormal ordinary library opens separately
from the worker's own module reference.

The [v3 SDK](../../docs/e3-experimental.md) and
[backend evidence](../research/evidence/e3-backends/) establish native
copied submissions, adaptive FIFO, queued ncnn cancellation, receipt
drain, backpressure, allocation rollback, and expunge after abandoned
real SNN work. Cancellation during a real mutable batch passed with an instrumented
observation window. Production v3 completed both independent legacy
clients in separate boots. Backend execution remains serialized even
with concurrent context workers. See the [validation report and reproduction](../research/evidence/e3-backends/README.md).

An instrumented real ncnn forward pass verified running cancellation,
successful computation return and a single canceled terminal event with
no output exposure after quiescence. Ordinary abandoned opens may keep
the module resident. Forced removal inside critical regions is outside
the supported contract. Backend serialization is a conservative E3
policy. The [final acceptance report](../research/2026-12-08-e3-acceptance.md)
was approved by the owner. Parallel backend execution is a future opportunity.
