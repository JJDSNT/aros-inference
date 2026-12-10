# Event-driven inference worker dispatch

The Exec work signal now wakes a worker after successful admission,
cancellation, partial acknowledgement and explicit stop. State changes
and signaling happen under the worker gate. A submission before the
worker checks the queue is visible in that check. A submission after
the check and before Wait leaves the work bit pending. Coalescing is
safe because each wake rechecks runnable state and drains available
work. Only the timer bit is cleared before arming the idle watchdog.

A private timer.device request bounds abandoned-owner detection to
200 ms of idle wait, plus scheduling and any in-flight backend call.
The worker aborts and drains the request on early wake, and releases the
timer resources before normal or orphan disposal. Failure to allocate
or open the timer preserves the old two-tick polling. Backend
synchronization, queue policy and the public interface are unchanged.

| Variant | Idle dispatch p95 / p99 ms | Loaded KWS p95 / p99 ms | Lost windows per 100 | Idle waits / charged CPU in 4 s |
| --- | ---: | ---: | ---: | ---: |
| Two ticks | 30.4 / 35.1 | 150–165 / 195–200 | 12–13 | 94 / 3.35 ms |
| One tick | 20.0 / 20.2 | 115–120 / 170–185 | 9–10 | 176 / 6.31 ms |
| Exec signal plus timer | Below guest resolution | 55.0 / 120.0 | 4 | 20 / 0.73 ms |

The baseline and one-tick latency rows reuse the previous comparison
on the same hosted x86_64 bench. The event rows each have one trace.
Idle CPU is guest worker task accounting from separate diagnostic
builds, excluding host and timer service CPU. Event-loaded backend
wait p99 was still 60 ms. The SNN reference, exact KWS scores and
16 generation tokens passed. The SNN wrapper took 1.42 s in the
event-loaded run, including setup and cleanup. Generation completed
in 3.56 s. Single-run differences in overlap prevent attribution
of that wrapper outlier to dispatch alone.

The idle and loaded runs verified completion of all admitted windows.
The lifecycle client closed an idle context and cancelled a generation
paused on a retained partial. The existing E4 integration validated
context limits and acknowledgement/backpressure. The abandoned-owner
client validated disposal and library expunge with a partial pending.
The probe and traces qualify hosted non-SMP x86_64.

[Raw evidence](evidence/dispatch/) ·
[Earlier contention comparison](2026-12-09-inference-contention.md)
