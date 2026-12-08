# E3 experimental asynchronous execution proposal

Review requested before adding SDK vectors. Keep E1/E2 synchronous behavior, version requirements and vector positions. E3 extends Request and adds an opt-in execution context. An execution context groups a client's worker, event delivery and quotas. It does not replace Model, Session, Tensor or Backend. LLM and diffusion can later exercise this contract.

## Common dispatch

Both paths use the same request preparation, admission, capability checks, execution adapter and completion code. The prepared Request binds to the Session's selected Backend and retains Session and transitively Model. It snapshots options and bindings while under the caller's ownership. Existing synchronous calls execute inline in the calling task, with the same status and output behavior. On a session with admitted asynchronous work they return busy to preserve ordering. The asynchronous path sends the prepared work to a library-owned worker. Internal execution uses an admitted Request's references and the same adapter, with public task-affinity checks performed only at the caller boundary.

The first configuration uses one bounded worker per opt-in client, with a global cap on workers. Keep at most one running operation per Session and FIFO ordering within it, including adaptive reward. Separate scheduler/ownership synchronization from backend serialization. Keep the existing serialization gate initially, including for ncnn and its CRT. Start with interleaving between independent Sessions. Parallel execution across models or backends is a capability to validate later under the intended AROS and SDK combination. Control and polling must remain responsive while a backend call holds its own execution gate.

## Request state and event delivery

1. **Submit.** Validate session ownership, model/backend capabilities, bindings, dimensions and limits. Reserve queue, bytes and terminal-event capacity before copying or accepting. Commit admission under the scheduler lock. A rejected submission produces no terminal event.
2. **Track.** Opaque Request identity includes a generation or equivalent freshness guarantee. Poll a status snapshot without holding the backend gate. Distinguish queued, running and terminal status from cancel intention and from outstanding event receipts. A wait deadline can expire while the operation remains active.
3. **Finish.** The queued worker, cancellation path and commit path arbitrate under one protocol. Effective terminal status can only be published once. Publication follows backend quiescence in E3. It commits staged output or a documented state effect. Polling does not consume its terminal event.
4. **Deliver.** Use a task-owned Exec Message Port supplied through an explicit registration. Reserve a library-owned terminal envelope per admitted Request, with a library-owned reply port. The owner uses the port signal as a wake-up, drains with GetMsg and returns each envelope with ReplyMsg. Ack returns the transport reference and its budget. The SDK event data is a bounded snapshot. Handles are subject to their separate release rules. A successful local enqueue does not guarantee handling after the owner exits.
5. **Reclaim.** Require quiescence, prior delivery/reply references cleared, and handle release. An old signal or stale generation must not complete a newer operation. The execution context remains alive while messages or worker references exist.

One completion port can serve many Requests. The caller keeps its port and signal valid through context shutdown, drain and acknowledgment. The worker owns its reply port through the last receipt. A library-owned mailbox with client polling is an alternative if the caller-port obligations prove too fragile. Avoid callbacks for E3. Native signals coalesce. A received signal does not count operations or prove a message exists.

## Buffers, state and cancellation

Use library-owned copies or bounded staging for asynchronous inputs and outputs in E3. The operation sees input bytes copied before successful submit returns. Allocate/reserve known output bounds at admission. Output can be copied out after terminal success; define ownership of retained results explicitly. E1/E2 synchronous callers keep their borrowing rules and output-on-success semantics. Copied inputs cost memory and bandwidth. Borrowed async buffers require a separate opt-in lifetime proof.

| Point of cancellation | Proposed effect |
|---|---|
| Queued | Remove or mark under scheduler synchronization before worker acquisition. Publish canceled after confirming no backend execution. |
| Running stateless ncnn | Request cancellation cooperatively. The existing kernel call can be noninterruptible. Allow it to return, discard staged output if cancellation won before commit, then publish canceled. |
| Running E2 temporal/adaptive SNN | Treat the initial bounded step/reward batch as one committed operation once it starts applying mutable state. A late cancel is observed but the batch can finish with success and its effects. Report the committed effects accurately. Preserve the same backend and do not replay learning. |
| Committed | Return the already determined status. Late cancellation cannot change output/state. |

Optional future stateful checkpoints could acknowledge cancellation at a defined tick or generation boundary and report the committed prefix. A timeout ends a wait and does not prove storage release or rollback. Separate Request cancellation from Reset. E2 reset/import/export return busy while the Session has queued or running work in E3. No synchronous operation can overtake earlier async work.

## Limits, shutdown and expunge

Bound admitted Requests and retained bytes at global, context and Session levels. Include running operations, retained outputs, unacknowledged envelopes, and worker/stack budget. Use fair selection across ready sessions with per-session FIFO. Return backpressure immediately at admission, releasing scratch reservations on failure. Terminal envelopes have reserved capacity. Future progress may be coalesced. Structured partial results need a separate bounded quota, sequence and acknowledgment, with a defined pause/discard policy and the final status reserved independently.

Ordinary Session release returns busy with pending work. Explicit context shutdown stops new admissions, cancels queued work and requests cooperation from running work. The owner drains and replies to completion messages, awaits proven worker exit, reaps its child, and then releases Session/context handles and ports. Control remains in ordinary task context. Require explicit client shutdown before its final CloseLibrary. Guard library expunge independently with module holds for workers, queued/active Requests and publication references. Expunge can refuse nonblocking and preserve LIBF_DELEXP. A worker cannot drop the final module hold itself while returning through module code. The joining caller releases that hold after child termination with its own library reference still held. Never join or wait in Close/Expunge hooks. Unexpected client death is an unresolved recovery case. Retaining resources and refusing expunge is the safe initial behavior for references whose quiescence cannot be proved.

## Planned acceptance after review

1. Build private scheduler and adapter tests for admit/refuse, stale identity, FIFO, saturated queues/bytes and lost/coalesced signal avoidance. Test rollback with queue, worker and allocation failures.
2. Run hosted existing E1/E2 clients after dispatch changes. Test async parity with the retained MNIST and synthetic SNN fixtures. Exercise queued and running cancellation, owned-buffer copies, adaptive commit boundary, bounded event receipts, independent clients and mixed sync/async ordering.
3. Test actual disk-library lifecycle in hosted x86_64. Attempt removal with work queued, running and delivered/unacknowledged. Drain after cancellation and verify worker join, final expunge, reload and repeated resource measurements. Instrument retained bytes separately from Exec free-memory readings. Audit worker-task ncnn CRT use before enabling async ncnn. Physical accelerators and agent integration remain independent.
