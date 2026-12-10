# Inference contention follow-up

The live AHI KWS increment is complete in its qualified scope. This
experiment uses the existing paced PCM replay to control workload and
measure inference in isolation from audio transport. The platform is the
same non-SMP hosted x86_64 guest and SDK at cf305037ad with GCC 10.5.0.
Each run offers 100 windows at 120 ms intervals and admits three KWS
requests per delivered window. Loaded runs start the language client
first and release the SNN client after the KWS graph start marker.
The exact KWS scores, existing SNN reference and all 16 generated
tokens passed. No public contract or runtime implementation changed.

## Paired results

Latencies are in milliseconds. KWS percentiles cover admission to owner
receipt. Ready and gate p99 refer to different phases of the same trace.
Generation is submit to terminal in seconds. The SNN wrapper duration
includes loading, execution and teardown.

| Build and workload | KWS p95 / p99 | Ready p99 | Gate p99 | Lost / 100 | Generation s | SNN wrapper ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Baseline idle | 30.4 / 35.1 | 35.1 | 0 | 0 | — | — |
| One tick idle | 20.0 / 20.2 | 20.2 | 0 | 0 | — | — |
| Baseline loaded A | 164.9 / 200.0 | 195.0 | 115.0 | 13 | 4.245 | 199.7 |
| Baseline loaded B | 150.1 / 194.6 | 189.6 | 125.0 | 12 | 4.255 | 14.9 |
| One tick loaded A | 115.0 / 185.0 | 174.9 | 105.0 | 9 | 3.915 | 20.0 |
| One tick loaded B | 120.0 / 170.0 | 165.0 | 85.0 | 10 | 3.880 | 15.0 |
| Two-token prefill A | 210.0 / 255.0 | 235.0 | 184.9 | 16 | 4.785 | 14.9 |
| Two-token prefill B | 170.0 / 200.0 | 200.0 | 130.0 | 12 | 4.120 | 14.9 |
| Generation outside global gate | 105.0 / 139.9 | 105.0 | 0 | 5 | 4.230 | 14.9 |

The baseline is unmodified HEAD with request tracing enabled. All
alternatives are local one-factor relinks of the same instrumented
sources. The one-tick variant changed only the orphan-aware idle
Delay(2) to Delay(1), retaining orphan checks. The prefill variant
changed only the maximum tokens per prefill slice from eight to two.
The gate control bypassed BackendLock only around async generation, in
this isolated workload. It was run once and does not establish general
thread safety. Its generation slice durations describe execution
elapsed time, even though the analyzer uses the same hold label.

## Interpretation and decision

- **Dispatch and scheduling.** The idle control reduced p99 by about
  15 ms without any gate wait. This isolates the idle polling component.
  The previous same-core host busy control showed additional dispatch
  and owner-notification variation without gate wait. This round did
  not repeat that host intervention.
- **Queue and serialization.** All traces have zero instrumentation drops.
  Ready depth at admission reached three, the producer's deliberate
  limit. A request at the head can still suspend on the shared backend
  semaphore and delay following requests. Bypassing the gate for
  generation removed measured KWS gate waits and cut the tail, while
  ready wait and missed windows persisted. Independently computed phase
  percentiles must not be summed. The 199.7 ms SNN wrapper outlier in
  one baseline includes operations that also acquire the global lock.
  The benchmark does not attribute that entire difference to SNN ticks.
- **Operation granularity.** Standard prefill held the gate for 820–830
  ms for five tokens. Splitting it into 2+2+1 reduced the maximum prefill
  hold to 325–425 ms. One-token decode was unchanged in design, and
  the two split runs did not improve KWS tails or loss consistently.
  Initial prefill generally precedes the KWS measurement or clips its
  beginning with this launch sequence. This control cannot establish
  benefits for long prompts deliberately aligned to the window stream.
- **Production decision.** Retain the current implementation. The
  one-tick change is the best bounded candidate for dispatch latency,
  but the experiment did not qualify extra idle wakeups, CPU cost or
  owner-abandonment behavior. Prefer testing an interruptible timed idle
  wait with the same orphan contract before changing the default.
  The ungated result motivates auditing ownership and in-flight lifetime
  before separating model/session registry synchronization from backend
  execution. The diagnostic bypass must stay out of production. A
  voice-specific queue or scheduling class is unnecessary for these tests.

[Logs, builds and phase distributions](evidence/inference-contention/)
