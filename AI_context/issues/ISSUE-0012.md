# ISSUE-0012 — Remote inference

Status: backlog.

Scope: Investigate optional remote runtime services, engine-native remote compute (including pinned ggml RPC feasibility), distributed model execution, endpoint identity, transport, trust, privacy, admission, cancellation and effect semantics. Compare explicit configuration and optional DNS-SD discovery; discovery is not trust. Distinguish remote consumption from optional E7 serving.

Completion: Document pinned protocol/backend boundaries, feasibility, security and fault-test plans; no local hardware abstraction for opaque services or mandatory transport. Map evidence to M0/M3/M4/M5/M6/M8/M10 and the follow-on functional gates in [heterogeneous and distributed compute](../../docs/heterogeneous-compute.md). Require separate approval for implementation. No implicit remote fallback, unauthenticated public RPC or claim of remote completion after disconnect.

Follow ADR 0001 and AGENTS.md. Record exact source revisions, evidence, limitations and licensing. Compute work is research/reference architecture/PoC; inference is the functional delivery target. No unrelated upstream changes.

## Research checkpoint — 2026-12-18

[Intermediate checkpoint](../../docs/inference-routing-research.md): research R1–R3 and R7 cover external candidate references, optional resolver/candidate handoff, provider capability discovery vs telemetry vs privileged management, and Open Inference Protocol V2 alongside E7 API references. Preserve explicit endpoint trust and authorization, distinguish queue and custom HTTP protocols, no new implementation approval; status remains backlog.

## FinOps refinement (2026-12-18)

The [research checkpoint](../../docs/inference-routing-research.md#9-owner-refinement--feature-scoped-dependency-and-finops-2026-12-18) extends R3/R7 to provider rate/meter semantics, reported vs billed cost, and uncertain exposure on failed/cancelled/disconnected workloads. No live billing or resource provisioning authorized.
