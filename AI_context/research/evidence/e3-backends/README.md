# E3 native backend validation

Tests use the disk-loaded v3 inference.library on the pinned AROS hosted
x86_64 image. The legacy compatibility tests ran in separate boots. The
[unrelated joint-sequence fault](../e3-dispatch-control/README.md) remains
recorded with its cause undetermined.

| Evidence | Observed result |
|---|---|
| `e3alloc.log` | Forced first request-allocation failure in each context, rollback, successful retry, two worker contexts, copied input, bounded queues, queued ncnn cancellation, FIFO adaptive requests, drain during close, delayed expunge. |
| `context-requests.log` | Context cap and explicit join. Separate client exits with two real SNN requests, including a terminal event already retrieved. That client closes its ordinary Exec open before exit. The worker's reference keeps delayed expunge pending, then drops on exit. |
| `e3running-instrumented.log` | A 400-tick SNN fixture has 65,536 edges. An instrumented pause after the first real tick creates an observation window while the backend gate is held. The client observes the running effects boundary, requests cancellation and immediately reads the intent while the request remains running. Final success includes committed effects. A late cancel produces no second event. |
| `e3running.log` | With no instrumentation the production SNN batch completed before the client sampled the running boundary. This attempt provides no running cancellation evidence. |
| `e3-e1.log`, `e3-e2.log`, `e2-coexist.log` | The existing independent E1 and E2 clients completed on the production v3 library. Both legacy ncnn runs and the async run matched 20/20 independent reference logits each. Max absolute errors were 3.58e-10 for zeros and 4.17e-7 for the ramp. |

The worker and scheduler run in distinct Exec tasks. ncnn and SNN use
the same backend semaphore, so simultaneous native kernel execution
remains outside this evidence. The running cancellation test establishes
control responsiveness during an instrumented real SNN operation. For
ncnn, native coverage demonstrates cancellation before execution. Its
running adapter allows the kernel to finish and discards output if
cancellation wins before the terminal transition.

## Reproduction

Use the [pinned production or instrumented build](../../../../docs/build-e2.md).
Set `INFERENCE_TEST_ALLOCATIONS=1` when building the instrumented variant.
Stage the appropriate library, MNIST-12 and original synthetic LIF artifacts
as `Libs/inference.library`, `e1-weights.bin` and `e2-model.lif` in a
persistent guest copy. Compile the chosen test with the AROS cross GCC
using `-std=gnu11 -Wall -Wextra -Werror -O2 -I<stage>/Developer/include`.
Run each command in its own boot using
`tests/e3/run_hosted.py <guest> <bootstrap-log> 'FailAt 21' 'C:Stack 131072' <command>`
and verify pass markers.

- Production `tests/e3/context.c`, installed as `C:e3context`.
- Instrumented `tests/e3/async_backends.c`, installed as
  `C:e3backends`, with `--alloc`.
- Instrumented `tests/e3/running_cancel.c`, installed as `C:e3running`.
  Generate `e3-busy.lif` with `tests/e3/make_busy_lif.py`.
- Production legacy E1 `C:inferencetest SYS:e1-weights.bin --verify`
  and E2 `C:snntest SYS:e2-model.lif --coexist`, in separate boots.
  Use `e1-probe/compare.py` with the stored E1 reference and the output
  logs to compare all logits.

The large fixture and the E2 synthetic topology are original MIT project
data. Pestinha remains the external behavioral reference for the SNN design.
Neither its code nor its topology is incorporated in this test.

## ncnn running cancellation

Compile `tests/e3/ncnn_running_cancel.c` against the instrumented staged SDK
and run it as `C:e3ncnncancel`, without redirecting its stdout, with the
instrumented library installed. The guest trace
`ncnn-running-verified.log` places the cancel request after workspace
allocation inside the forward path, before extraction returns, and before
the single canceled completion. The client verifies that the CANCELED
outcome has no result bytes and leaves its destination intact. The
test-only pause is selected by a valid input pixel value and is absent in
the production build.

The final production module also passed the targeted standalone ncnn parity
check. The log is in `final-production-ncnn.log`.
