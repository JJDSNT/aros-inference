# ISSUE-0013 — Scheduling

Status: backlog.

Scope: Investigate fairness, backpressure, non-preemptible work, reset scope and multi-client execution.

Completion: Reference policy and bounded PoC criteria; inference safety is required, production generic scheduler is not.

Follow ADR 0001 and AGENTS.md. Record exact source revisions, evidence, limitations and licensing. Compute work is research/reference architecture/PoC; inference is the functional delivery target. No unrelated upstream changes.

## Research checkpoint — 2026-12-18

[Intermediate checkpoint](../../docs/inference-routing-research.md): research R2/R4–R6/R8 extends the study to model/provider routing vs resource admission, bounded candidate snapshots, filter/score policies, session affinity, source-reviewed conservative serialization, SMP/task lifetime and matched overhead experiments. No generic compute scheduler or daemon mandate, no new implementation approval; status remains backlog.
