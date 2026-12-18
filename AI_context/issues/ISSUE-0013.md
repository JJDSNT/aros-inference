# ISSUE-0013 — Scheduling

Status: backlog.

Scope: Investigate fairness, backpressure, non-preemptible work, reset scope and multi-client execution.

Completion: Reference policy and bounded PoC criteria; inference safety is required, production generic scheduler is not.

Follow ADR 0001 and AGENTS.md. Record exact source revisions, evidence, limitations and licensing. Compute work is research/reference architecture/PoC; inference is the functional delivery target. No unrelated upstream changes.

## Research checkpoint — 2026-12-18

[Intermediate checkpoint](../../docs/inference-routing-research.md): research R2/R4–R6/R8 extends the study to model/provider routing vs resource admission, bounded candidate snapshots, filter/score policies, session affinity, source-reviewed conservative serialization, SMP/task lifetime and matched overhead experiments. No generic compute scheduler or daemon mandate, no new implementation approval; status remains backlog.

## FinOps refinement (2026-12-18)

The [research checkpoint](../../docs/inference-routing-research.md#9-owner-refinement--feature-scoped-dependency-and-finops-2026-12-18) now treats cost-aware routing, budget admission/reservation, attributable usage, uncertain charges and cost per successful workload as first-class R4–R6 criteria. Compare direct feature-specific Passarela dependency on its merits with adapter alternatives; preserve current ABI, independent baseline, active scope and backlog status.
