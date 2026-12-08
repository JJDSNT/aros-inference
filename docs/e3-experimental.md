# E3 experimental SDK

Version 3 appends execution-context and request vectors to the E1/E2
interface. Context creation is implemented for pinned hosted x86_64 AROS
with one CPU and the non-SMP Exec ABI. The interface remains experimental.

- Open the library at version 3 and create a task-affine context. It owns one
  worker shared by the sessions submitted to it. The current global cap is
  four contexts. Each context retains at most 32 requests and 256 KiB of
  request allocations. Each session can have at most eight retained
  requests and binds to one context until those requests are reclaimed.
- Submit an `InfRequest` with `InfSubmitA`. Supply input metadata and data,
  and leave the output pointer null. The library copies the input and
  determines output metadata from the model. `INF_ASYNC_EVALUATE` executes
  ncnn. `INF_ASYNC_ADVANCE` executes SNN and accepts E2's optional reward.
  An admission error creates no completion. Session release and synchronous
  changes to that session return busy while requests pin it. Reset and
  learned-state import/export remain synchronous.
- `InfPollRequest` snapshots a live handle. `InfCancel` records intent.
  Queued cancellation skips the backend. Active ncnn can return naturally
  before staged output is discarded. SNN uses a whole-batch state-effect
  boundary. After that boundary, a successful batch reports both
  cancellation intent and committed effects. Terminal results follow
  backend return. Result copy requires an independent destination buffer
  and a successful terminal request.
- `InfCompletionSignal` provides an Exec signal mask. The library owns that
  signal bit. Drain `InfGetCompletion` until `INF_EMPTY` before waiting again.
  Signals can coalesce. The backing Exec ports are private and passive.
  The library sends the wake-up only after checking the task ID and address
  under UP scheduling exclusion. Consumers never hold a raw port or
  Message pointer. `InfAckCompletion` replies to the dequeued envelope.
  Handle release is separate. Both are required to reclaim a slot.
- `InfCloseContext` closes admission and requests cancellation. Busy means
  there are retained handles or completions. Release and acknowledge them,
  then retry close. A successful close joins the worker. Keep the caller's
  ordinary library reference through the last API call. Worker-held module
  references cover the DOS exit handoff independently.

Independent contexts can have work admitted and picked up by different
tasks. Both adapters share a backend execution semaphore as a conservative
library policy for E3. Future parallel execution requires its own validation.
Cancellation, polling and completion management use a separate scheduler gate. The worker polls on idle, currently every two DOS ticks,
so admission-to-execution latency can include that interval.

When a context owner exits, the worker quiesces, reclaims its copied
buffers and events, and reaps Model and Session handles of that task when
they are no longer pinned. Applications pair their ordinary
`OpenLibrary` and `CloseLibrary` references. Abandoned ordinary opens may
keep the module resident. Forced task removal during a public vector or
while the task owns a native semaphore is unsupported. The library retains
its module reference if it cannot establish safe shutdown.
[Acceptance and source audit](../AI_context/research/2026-12-08-e3-acceptance.md)
