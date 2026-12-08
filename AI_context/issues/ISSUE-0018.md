# ISSUE-0018 — E2 Stateful and Adaptive Neural Execution

Status: closed following owner approval. E2 is complete on hosted x86_64. Exec free-memory measurements did not resolve the tiny SNN workload allocations. Native fine-grained memory accounting remains follow-up evidence. See the [native acceptance report](../research/2026-12-07-e2-native.md).

Deliver a second functional CPU backend in inference.library. The sparse LIF backend uses C and has no ncnn dependency. Sustain the E1 ncnn backend and its client. Demonstrate both through independently linked clients on hosted x86_64 AROS with model/session lifecycle, malformed input handling, resource cleanup, measurements and recorded evidence.

Implement a private backend registry with identity and capability declarations, deterministic automatic selection by format and required capability, and explicit application selection. Assign a backend once at successful model preparation, retain it through sessions, and refuse incompatible formats or unsupported operations. Expose temporal advance, reward, reset and learned-state persistence through a reviewed experimental SDK contract. Preserve Model immutability, session state isolation and bounded synchronous Requests.

Validate independent synthetic fixtures and autonomous trajectories against the external Pestinha reference. Separate deterministic replay from production random streams and learned-only persistence from a complete checkpoint. Keep the library MIT and evaluate Pestinha-derived material and application adapters separately. Dynamic plugins, adaptive fallback, session migration, asynchronous execution, agents integration, UI, physical accelerators and full m68k portability remain outside E2 acceptance.

- [Interface proposal](../../docs/e2-interface-proposal.md)
- [Host evidence and reproduction](../../tests/e2/README.md)
- [Approved reference research](../research/2026-12-07-pestinha-snn.md)
