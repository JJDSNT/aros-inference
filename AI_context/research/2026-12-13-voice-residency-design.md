# Voice latency work against the planned architecture

2026-12-13. Before implementing the latency interventions agreed in
[the baseline](2026-12-13-conversation-latency.md), the owner asked for a
review of the full voice roadmap and of the library contracts for
admission, estimates, models, sessions and release, so the work uses
what is planned instead of building parallel mechanisms in the
application, and so model residency adapts to the resources available.

## What the roadmap and contracts already plan

| Source | Planned item | Bearing on latency |
|---|---|---|
| ADR 0002 | The library owns estimates and admission per backend; admission at load decides; a backend without a reliable estimate reports unknown; the library reuses sessions, buffers and caches; feasibility query and per-Model statistics kept possible, not implemented | Residency must ask the library, not estimate memory in the application |
| ADR 0002, llama.cpp backend | `estimate` (artifact only) and `admit` (system only) | Already used for the LLM |
| ORT backend (source) | No estimate and no admission: `inf_ort_load` calls `CreateSession` directly | **Gap.** STT and Piper loads are not admitted; an application margin would duplicate the library's role |
| Library (source) | One `backend_lock` around every backend call; generation runs in the library's own task, one microbatch or token per slice | Synthesis can interleave with generation at slice granularity; no parallel kernels, as the roadmap states ("concurrent admission does not imply parallel kernels") |
| Library (source) | Async submission (`InfSubmitA`) covers E3 `InfRequest` only; named-tensor ORT requests are synchronous | Streaming synthesis runs in the voice process between generation slices |
| VO1 | Common PCM contracts, sample clocks, bounded queues, ownership | The playback queue for streaming uses them |
| VO2/VO3 | Descriptors with model identity; minimal sessions and Voice Profiles with a resource policy; admission before activation; drain old sessions; shared immutable models where the backend allows | Residency belongs to voice sessions/profiles, keyed by model identity, policy declared in the profile |
| TB4 | Bounded chunk delivery and AHI playback; cancel, slow sink, underrun, device loss, repeated close | **This is the streaming playback step**: anticipate it rather than build a KITTY-only path |
| TB5 | Long text segmentation, pt-BR normalization | Sentence segmentation of streamed tokens; the 256-ID split already lives here |
| S4 | True streaming STT with partial and final events | JVscribe is not causal; after residency its inference is 0.4–0.5 s, so S4 stays later |
| VO9 | Endpointer-driven admission | Admission when speech ends, not at startup, fits adaptive residency |
| VO10 | Interrupting the active AHI write, render reference for AEC, stale output rejection | The TB4 queue is the render path barge-in and AEC will need |
| ISSUE-0027 | Count backend allocations before the weights | Same admission work, other backend |

## Revised design

Responsibilities stay where ADR 0002 puts them.

**Library (infrastructure).** Add an estimate and admission to the ORT
backend, calibrated on the target as for llama.cpp, using the same
reserve for the rest of the system. An ORT load the system cannot hold
returns `INF_NO_MEMORY` before `CreateSession`. No new public interface.
Later, with approval: the feasibility query and per-Model statistics
(memory, load time) that ADR 0002 keeps possible; possibly evictable
models that the library reloads on use.

**Voice layer (reusable, `apps/voice-sessions`, the seed of VO3).** One
slot per model identity, independent of the others, with three states:
resident, transient and backing off.

- Acquire on use, or at idle right after the worker is ready, never as a
  fixed startup decision. The library's admission decides; the voice
  layer computes no memory margins of its own.
- When admission refuses, run the turn transient: load, use and release
  in the same process, with the same code path. Release idle resident
  slots first when the model needed now is refused, in order of least
  benefit per byte.
- Benefit per byte comes from observed statistics: the measured load
  time and the memory a load took (Piper about 5 s for 75 MB, STT about
  2.5 s for 100 MB, so Piper first). They are replaced by library
  statistics when those exist.
- Recover at idle: after a turn, try one backing-off slot at a time,
  highest benefit first, and only after its backoff expired. The backoff
  doubles after each failed or evicted residency, so loads and releases
  cannot cycle.
- Runtime pressure: later, an Exec memory handler that only flags
  pressure and signals the worker, which releases idle slots at the next
  safe point. The handler itself frees nothing.
- Release never touches a session that an operation in progress uses.

**Streaming (TB4 and TB5).** Segment the token stream into sentences,
phonemize and synthesize each as soon as it closes, and queue its PCM to
AHI in order with double-buffered writes. Each chunk carries its sample
position and its envelope, so the KITT display follows the chunk that is
playing. Stop aborts the active write and drops queued and pending
chunks; results of an ended generation are rejected as now.

**Context.** One system prompt for typed and spoken turns. The 8-token
microbatches stay; their determinism qualification is unchanged.

Each step is measured alone against the baseline.
