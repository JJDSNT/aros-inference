# Development instructions

Read README, docs/adr/0001-inference-first.md, docs/adr/0002-execution-infrastructure-and-modelhub.md, docs/architecture.md, docs/roadmap.md and AI_context/current_state.md before work. Inference is the production target; compute is research/reference architecture/PoC only. Do not turn generic compute or physical NPU support into mandatory release gates. Reuse existing AROS infrastructure; do not modify upstream or create separate repos without approval.

Prefer C for new native components, including SNN/LIF backends. Keep third-party runtimes in their own languages and use Python/NumPy for independent reference experiments.

Work by internal issue. Pin source revisions and SDKs, distinguish source findings from executed tests, record licensing and firmware dependencies. Use small experiments with explicit hypotheses and pass criteria. Prefer host checks before costly AROS runs; stop on crash/stall; repeat only invalidated evidence. Preserve raw evidence and update current state. Do not freeze ABI before evidence or promise hardware support without validation. Keep agent integration optional. Report blockers and scope changes for review.

Every external library port or adaptation for AROS, including blocked experiments, must be reproducible from this repository. Version exact upstream inputs, dependencies, checksums, patches, configuration, acquisition and build scripts, licensing and clean reproduction steps. Ignored directories contain only downloads and generated or raw working artifacts. Follow [AROS port reproducibility](docs/aros-port-reproducibility.md).

For voice work, follow the [formal native voice module boundary](docs/voice-architecture.md#formalized-native-voice-module): reuse existing components, qualify independent consumer contracts, no new LLM/history in voice or required separate library. Follow VO0–VO13 in docs/voice-roadmap.md and track evidence in ISSUE-0022. Owner direction (2026-12-16): robust native KITTY is the shared Inference/Agents Express reference delivery; read [the revised delivery plan](docs/roadmap.md#inference-express--kitty-reference-delivery) before work and prioritize evidenced lifecycle, current Agents SDK compatibility, and reusable voice-stage/consumer gaps. Follow the [proposed joint roadmap](https://github.com/JJDSNT/aros-sapience/blob/main/docs/kitty-express-joint-roadmap.md): finish previously committed Inference work and get owner acceptance of J0 before new joint implementation. Inference remains usable standalone; no mandatory Agents dependency. Agents AG-UI serving and Inference E7 OpenAI-compatible serving are distinct service surfaces. KITTY's delivered integration is direct native; SE2 and experimental AG-UI validation are deferred outside this Express. The voice authorization supersedes earlier voice research holds, with the rest of E6 and pending MCP expansion still paused.

First functional delivery is E1 inference.library; read docs/first-delivery.md. Prioritize ISSUE-0002 and ISSUE-0005 before ISSUE-0014. Do not wait for compute PoCs. Do not claim E1 from a host-only demo or statically linked client; require actual AROS library execution and trained model evidence.

## AROS toolchains, SDKs and shared workspaces

AROS toolchains, SDKs and working rules live in `~/aros-sdk` (own git repository, https://github.com/JJDSNT/aros-sdk). Follow `~/aros-sdk/POLICY.md` and `~/aros-sdk/WORKFLOW.md`; read and update `~/aros-sdk/WORKSPACES.md` before creating, switching, building in, testing with or deleting any AROS worktree, build, image or shared host resource. Work only in directories your agent owns.

## Endianness independence (required)

Follow the [shared endianness policy](https://github.com/JJDSNT/aros-sdk/blob/main/POLICY.md#7-endianness-independence). Design portable code for both little-endian and big-endian targets; never implicitly depend on host byte order. Use explicit format/protocol conversions at binary boundaries, preserving existing native ABI semantics. Do not infer big-endian runtime qualification from cross-compilation or host tests.

Priority retrospective audit: record a dedicated open work item in the existing tracker and integrate audit findings into the current development cycle without changing existing Express acceptance or reopening qualified milestones.

Audit focus: pinned inference backends and model loaders (GGUF, ONNX and relevant formats), tensor/quantization representations, floating-point and audio sample data, model metadata, runtime configuration and native library interfaces; preserve the existing m68k probes as partial evidence. Record exact revisions, configurations, findings, corrective actions, byte-vector/interoperability tests and actual LE/BE qualification or blockers. Preserve approved priorities and Express scope.
