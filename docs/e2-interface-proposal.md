# E2 experimental interface proposal

The conceptual proposal was approved. See [build and verify E2](build-e2.md) and the shipped experimental declarations. Implemented names include InfGetBackendInfo, InfRunRequestA and InfSessionControlA.

## Backend discovery and selection

Retain the E1 vector behavior and the ncnn backend ID. Extend library implementation versioning so that clients must open a version supporting E2 before using its vectors. A proposed `InfGetBackendInfoA` reports a stable experimental backend ID, supported formats, capabilities and limits from a private static registry. Suggested capabilities are stateless FP32 evaluation, temporal advance, adaptive reward and learned-state import/export. Report support per prepared model where a backend can implement only a subset.

Extend model loading with a dedicated automatic selector distinct from the existing IDs and invalid values. Automatic selection checks artifact format and required capabilities against enabled backends before parsing, with a documented deterministic registry preference if more than one matches. A selected loader remains responsible for validating the artifact. A malformed artifact or preparation failure returns once without probing another backend. Explicit selection checks format and required capabilities on the requested backend and returns unsupported if they are incompatible. Backend identity belongs to the Model after load and follows through Sessions via their retained Model. A runtime error leaves that association intact. Discovery and dispatch use internal entries and implementation callbacks. Plugin loading remains future work.

## Requests and session controls

| Proposed operation | Semantics |
|---|---|
| `InfRunRequestA` with a temporal request | Task-affine synchronous call on an existing session. Versioned descriptor carries typed input/output bindings, bounded integer tick count and optional reward parameters. The model reports its time base and maximum ticks. Validation precedes any advance. The request applies inputs, advances ticks, publishes observations, and optionally applies reward for subsequent execution. Preserve ordering and document batch-sensitive rate filtering. |
| `InfSessionControlA` with reset | Reset the temporal state, pending activity, rates and eligibility. Caller selects whether learned coefficients and efficacy survive. RNG reinitialization requires an explicit seed or policy. Effects are local to the session. |
| `InfSessionControlA` with export/import | Versioned learned-only blob with a compatible model identity. Export reports required capacity. Import validates version, length, identity and every encoded value before committing. It changes learned state only. Applications own file I/O and atomic replacement. |
| Model/session queries | Report the selected backend, binding metadata, capabilities and tick size without exposing the engine's state layout. An optional diagnostic interface can provide bounded copy-out data such as spikes and rates in a future revision. |

The existing E1 model/session and inference calls remain the stateless path. A temporal request validates all shapes, value ranges and output capacities before changing session state. Preallocate session work buffers so that a validated bounded step does not allocate. Publish caller outputs after success. A backend that cannot commit a request atomically needs explicit failure semantics before advertising that request capability. Calls for unsupported capabilities return an unsupported status. Session ownership and busy behavior follow the E1 task boundary.

## Persistence and determinism

The host prototype uses a private little-endian binary64 learned-state blob containing a format revision, a model identity token, sensor efficacy and adaptive coefficients. This is a test representation. E2 SDK review must choose the artifact identity mechanism and serialization contract. A complete checkpoint would need the tick cursor, potentials, refractory and adaptation state, pending spikes, inputs, eligibility, rates and PRNG state. Checkpoint and resumption semantics remain separate from learned-state import.

Use integer ticks as the common representation. The C reference engine uses 1 ms per tick for the tested model, explicit per-session seeds and a caller-supplied draw mode for host conformance. No Pestinha-specific channel names, motor choices, topology, wall-clock behavior or UI semantics belong in the generic vectors. An application adapter can translate those policies. Use the Pestinha project as external GPL-3.0 reference, alongside original synthetic MIT fixtures.
