# Post-E1 priorities for review

E1 is complete on hosted x86_64 AROS. The following order is a proposal for the next authorization. The experimental API and ABI remain open to revision.

| Priority | Front | First decision and evidence |
|---|---|---|
| 1 | Temporal and adaptive execution with Pestinha, ISSUE-0015 | The pinned Python/NumPy reference and sparse C backend proposal are ready for review. Validate an independent C engine before integrating private backend dispatch. See the [ISSUE-0015 report](../AI_context/research/2026-12-07-pestinha-snn.md). |
| 2 | Bounded m68k portability investigation | In parallel with the SNN reference work, verify a loadable module and fixed-model decoding on big-endian m68k where a suitable image is available. Measure footprint and throughput on a named configuration. The limited emulator proof now covers native loading and big-endian fixed-weight decoding. See the [m68k evidence](../AI_context/research/evidence/m68k-0015/README.md). Use the result to decide whether a full ncnn port or a smaller CPU path merits further investment. |
| 3 | Optional asynchronous contract | Use both synchronous backends and a bounded mock request to define queue limits, completion ownership, cancellation races, quiescence and shutdown. Start with Exec Message Ports and Signals. Keep model steps independent of OS scheduling. Defer public vectors until lifecycle tests justify them. |
| 4 | Language-model feasibility for agents.library | Audit the candidate runtime, model license, context and KV-cache footprints. Test a small separately licensed model on hosted x86_64, with reproducible tokenization and bounded iterative execution. Define the agents.library connection as an optional consumer of inference. Share internal findings with the async and stateful work before committing to a streaming ABI. |
| Parallel research | Compute and accelerators | Continue the existing Vulkan and virtual accelerator issues through bounded, evidence-driven PoCs. Neuromorphic systems can inform sparse event propagation and state locality under ISSUE-0015. Keep GPU, physical accelerator support and generic Compute outside the critical path for inference. |

Prefer C for new native components, including a future LIF/SNN backend. Keep third-party runtimes in their own languages and preserve Python/NumPy as the independent experimental reference. Model remains immutable. Task/session-owned recurrent, temporal and adaptive state stays separate from shared model artifacts.
