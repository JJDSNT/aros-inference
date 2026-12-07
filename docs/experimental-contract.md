# Experimental inference.library contract for E1

The E1 contract is approved under ISSUE-0005. Version 1 is implemented under ISSUE-0014. The SDK interface is experimental. See [build and usage](build-e1.md).

| Object | Proposed ownership and behavior |
|---|---|
| Backend | The library exposes backend identity and supported model formats and selects the E1 CPU adapter explicitly. The adapter owns model preparation and execution. A request for an unavailable backend, format or operator returns an unsupported status. |
| Model | A successful load creates immutable prepared state and retains or copies the artifact as needed. Every session retains its model. A failed load publishes no handle. The library validates explicit input sizes and supported limits before handing the artifact to the backend. |
| Session | A session owns its execution state and workspace. E1 admits one evaluation per session and returns busy for overlap. Serialize backend entry across sessions until independent task use is tested. Handles belong to the creating Exec task. Release a session before releasing the caller's last library open. |
| Tensor | Metadata specifies element type, rank, dimensions, layout, required bytes and alignment. E1 uses contiguous native FP32 with caller-owned input and output. Check shape arithmetic and byte limits before execution. Inputs remain borrowed through return. Validate aliasing and publish outputs only after successful computation. |
| Request | E1 represents execution internally and returns a terminal status synchronously. Future queued execution retains session, buffers and completion metadata until quiescence. Cancellation, terminal status, and last possible backend access have distinct semantics. |

SDK integration should use AROS-generated vectors and declarations. Use pointer-width-safe TagLists for optional settings and define handling of unknown tags. Keep model decoding and backend-specific C++ objects inside the library. Distinguish malformed artifact, unsupported operation, invalid binding, busy, resource exhaustion and execution failure. Catch backend exceptions at the library boundary where exceptions are supported, roll back partial state and leave output buffers untouched on failure.

Each client keeps a valid `OpenLibrary` reference through the last handle release and synchronous call. An explicit removal while clients still hold opens must defer expunge. Release backend state in ordinary task context. Keep Exec close/expunge hooks bounded and free of waits. Model-loading and execution use ordinary task context, independently of the caller's start-up sequence or stdio redirection. Tests should use separate client tasks to verify concurrent opens, resource ownership and shared runtime dependencies.

Future requests can report progress and publish explicitly owned partial results through bounded queues. A Message Port signal is a wake-up to drain completions. A queued message and its referenced data remain valid through receipt or reply. Generative engines may keep iterative state in a session or request and emit tokens, images, audio chunks or video frames. Keep model iteration and pipeline orchestration separate from Exec task scheduling. Optional agents and MCP integrations use the same consumer contracts.
