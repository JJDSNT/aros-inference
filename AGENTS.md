# Development instructions

Read README, docs/adr/0001-inference-first.md, docs/adr/0002-execution-infrastructure-and-passarela.md, docs/architecture.md, docs/roadmap.md and AI_context/current_state.md before work. Inference is the production target; compute is research/reference architecture/PoC only. Do not turn generic compute or physical NPU support into mandatory release gates. Reuse existing AROS infrastructure; do not modify upstream or create separate repos without approval.

Prefer C for new native components, including SNN/LIF backends. Keep third-party runtimes in their own languages and use Python/NumPy for independent reference experiments.

Work by internal issue. Pin source revisions and SDKs, distinguish source findings from executed tests, record licensing and firmware dependencies. Use small experiments with explicit hypotheses and pass criteria. Prefer host checks before costly AROS runs; stop on crash/stall; repeat only invalidated evidence. Preserve raw evidence and update current state. Do not freeze ABI before evidence or promise hardware support without validation. Keep agent integration optional. Report blockers and scope changes for review.

Every external library port or adaptation for AROS, including blocked experiments, must be reproducible from this repository. Version exact upstream inputs, dependencies, checksums, patches, configuration, acquisition and build scripts, licensing and clean reproduction steps. Ignored directories contain only downloads and generated or raw working artifacts. Follow [AROS port reproducibility](docs/aros-port-reproducibility.md).

For voice work, follow VO0–VO13 in docs/voice-roadmap.md and track evidence in ISSUE-0022. The voice authorization supersedes earlier voice research holds, with the rest of E6 and pending MCP expansion still paused.

First functional delivery is E1 inference.library; read docs/first-delivery.md. Prioritize ISSUE-0002 and ISSUE-0005 before ISSUE-0014. Do not wait for compute PoCs. Do not claim E1 from a host-only demo or statically linked client; require actual AROS library execution and trained model evidence.

## AROS toolchains, SDKs and shared workspaces

AROS toolchains, SDKs and working rules live in `~/aros-sdk` (own git repository, https://github.com/JJDSNT/aros-sdk). Follow `~/aros-sdk/POLICY.md` and `~/aros-sdk/WORKFLOW.md`; read and update `~/aros-sdk/WORKSPACES.md` before creating, switching, building in, testing with or deleting any AROS worktree, build, image or shared host resource. Work only in directories your agent owns.
