# ISSUE-0005 — Inference architecture

Status: [experimental E1 contract](../../docs/experimental-contract.md) approved. Version 1 is implemented and validated under ISSUE-0014.

Scope: Define model/session/backend lifecycle, capability selection, errors, async execution and fallback semantics.

Completion: E1 experimental native library contract supported by ISSUE-0002 evidence, including Exec open/close/expunge, opaque model/session/request ownership, typed tensor metadata, errors and synchronous execution. Study NNAPI deprecation, ONNX Runtime sessions, OpenVINO requests and IREE runtime separation. Defer stable ABI, universal graph IR and mandatory async implementation. See docs/first-delivery.md.

Follow ADR 0001 and AGENTS.md. Record exact source revisions, evidence, limitations and licensing. Compute work is research/reference architecture/PoC; inference is the functional delivery target. No unrelated upstream changes.

Design review: challenge the E1 contract against autoregressive and diffusion workloads, typed multimodal outputs, opaque intermediate state and optional progress/cancellation. Do not implement generative features for E1. See AI_context/research/2026-12-07-generative-inference.md.
