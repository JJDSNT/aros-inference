# ISSUE-0015 — Pestinha and adaptive neural execution

Status: research closed and approved. E2 implementation continues under [ISSUE-0018](ISSUE-0018.md). The [reference report](../research/2026-12-07-pestinha-snn.md) preserves the pinned Pestinha findings.

Pestinha is a candidate reference application for an optional SNN backend and a possible future consumer of inference.library, agents.library and mcp.library. The preliminary reading supplied by the project owner identifies Brain/LIFBrain as the replacement boundary around sensory stimulation, time advancement, motor activity, visualization and persistence. It describes recurrent Leaky Integrate-and-Fire neurons, habituation, synaptic plasticity and learning during execution. Confirm exact behavior in the chosen revision before preparing reference traces.

Compare a sparse scalar C implementation with custom ncnn operators using their existing C++ runtime interfaces and Python/NumPy as the independent reference, using identical scripted stimuli, time steps and initial state. Compare spike times, membrane state, motor outputs, weight changes and serialized state across save/resume, two independent sessions and target architectures. Record representation, random seeds, floating-point rules, resource cost and portable snapshot format. Treat learned weights and temporal state as session-owned data and explicitly test isolation. Audit code, assets, model data and persistence licensing at pinned revisions before reuse. The original repository declares GPL-3.0, and fork-specific terms require separate verification.

Survey neuromorphic architectures for sparse event propagation and state/memory locality as Compute reference research. No accelerator, training framework, E1 implementation or ABI extension is part of this issue. Any agents or MCP connection is a separate optional integration.

- [Original Pestinha](https://github.com/mille-okws/pestinha)
- [duOCELOT fork](https://github.com/duOCELOT/pestinha-duOCELOT)
- [JJDSNT fork](https://github.com/JJDSNT/pestinha)
