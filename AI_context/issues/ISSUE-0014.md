# ISSUE-0014 — First functional delivery: inference.library

Status: closed. The owner accepted E1 on hosted x86_64 AROS. The SDK API and ABI remain experimental. See the [implementation report](../research/2026-12-07-e1-implementation.md).

Implement and validate E1 as specified in docs/first-delivery.md. Native disk-loadable library, experimental SDK interface, independent CLI, CPU backend and real small trained model. Record host and AROS evidence separately. No stable ABI, mandatory accelerator, agent or compute PoC dependency. Closure requires review of actual AROS execution, numerical correctness and lifecycle/failure evidence. Follow AGENTS.md and ADR 0001.
