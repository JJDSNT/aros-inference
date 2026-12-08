# E3 acceptance on AROS hosted x86_64

The owner accepted E3 and closed ISSUE-0019 on 2026-12-08. The experimental v3 module runs the
ncnn and native C SNN backends through the common Request dispatcher.
The [SDK contract](../../docs/e3-experimental.md) describes the client side.

| Criterion | Evidence |
|---|---|
| Compatibility and parity | The independent E1 and E2 clients passed on v3 in separate guest boots. Both legacy ncnn invocations and the async invocation matched all 20 independent logits. SNN async adaptive batches matched synchronous trajectories in FIFO order. |
| Concurrent control | Independent native context workers share the backend gate. The scheduler gate remains available for cancel and polling during work. The synthetic CPU-bound probe established preemption between tasks. Both real backend probes verify cancel before terminal publication. |
| Request and resource ownership | Copied inputs, quotas, refusal at saturation, rollback on injected allocation failure, one terminal completion, acknowledged delivery, retained output, join and expunge are covered by the native clients and private host tests. |
| Abandoned v3 resources | A client exited with accepted work and an acquired event. The worker finished or canceled work, reclaimed context resources and released its independent module reference from DOS. Delayed expunge then completed. |
| Host sanitizer limits | AddressSanitizer and UndefinedBehaviorSanitizer passed the private scheduler checks. LeakSanitizer was unavailable under the execution wrapper. |

[Raw results and reproduction](evidence/e3-backends/README.md) · [Worker and port probes](evidence/e3-worker/README.md)

## ncnn cancellation

The instrumented build pauses in the custom allocator after the real
ncnn forward path acquires storage. While the worker is inside
`Extractor::extract`, the client records cancel intent, observes
`RUNNING` with the intent flag and receives no completion. The real
extraction resumes and returns successfully. The adapter subsequently
releases its working data and the backend gate. Only then does the worker
arbitrate the terminal transition and publish `INF_CANCELED`. Output
copy returns `INF_CANCELED`, reports zero bytes and leaves the destination
intact. A second completion is absent. Acknowledgment and handle release
precede worker join. The instrumentation gives an observation window
and carries no production timing guarantee. ncnn completes the kernel
cooperatively by returning through its normal path.

In the instrumented real SNN test, the first tick had already mutated the
session when cancellation arrived. The batch completed, and the event
reported both cancellation intent and committed effects.

## Exec lifetime contract

Source inspection used AROS `cf305037adbc34dbe47cc1777f2a560eda58232d`,
the pin used for the E3 Exec audit. The key paths are
`rom/exec/{openlibrary,closelibrary,remlibrary,remtask,exec_util,obtainsemaphore,releasesemaphore}.c`
and `tools/genmodule/writestart.c`.

- Ordinary open and close call the library vectors. The generated single
  base implementation maintains a shared open count. The task-removal
  path has no corresponding ordinary-library close pass. The application
  pairs its own opens and closes. Inference reclaims abandoned resources
  it owns, including its worker's independent reference. A surviving
  ordinary open keeps expunge deferred. No compensating closes or open
  count edits are performed.
- `ObtainSemaphore` waits for release when another task holds the lock.
  The task removal and ETask cleanup paths do not provide a safe
  semaphore-owner-death protocol for arbitrary signal semaphores.
  Unlinking a task cannot prove that it finished updating library state.
  The contract covers tasks that exit outside active vectors. Forced task
  removal in a critical region is unsupported. If quiescence cannot be
  established, retain references and the module conservatively.
- The `Exec_43_RemHead` combined-boot fault predates the common dispatcher
  in the tested configuration. Its initiating cause remains undetermined
  and the [control evidence](evidence/e3-dispatch-control/README.md) is
  separate from E3 acceptance.

## Backend concurrency

The shared backend semaphore is an inference.library design choice.
The reduced ncnn build disables OpenMP and ncnn thread support, uses a
per-operation Extractor and workspace, and disables the local allocator
pool. SNN stores mutable execution state in each Session. Neither
finding establishes a requirement for global serialization between
unrelated backends. The pinned ncnn/AROS C++ runtime and module-local
unwinder have been exercised under the existing gate. Removing that
gate needs a separate review of shared runtime state, allocators,
exception handling and per-session exclusion. Parallel kernels remain
outside the hosted single-CPU acceptance target and the v3 contract
does not promise them.
