# AROS Inference

A native, multi-backend, multimodal neural inference runtime for AROS, designed to support heterogeneous computing across CPUs, GPUs, NPUs, TPUs, FPGAs, and virtual accelerators.

The project aims to support conventional, stateful, adaptive, and generative neural inference across text, images, speech, audio, music, and video, including multimodal models.

It separates general compute infrastructure from model execution and remains independent of aros-agents and aros-mcp, while allowing future integration.

The production target is the inference layer (`inference.library`). The compute layer is explicitly limited to research, reference architecture, and bounded PoCs; a production compute subsystem is out of scope.

## First functional delivery (E1)

An experimental disk-loadable `inference.library`, CPU backend, SDK declarations and independent CLI executing a small trained neural network locally on AROS. See [E1 acceptance criteria](docs/first-delivery.md). Compute PoCs are parallel research, not prerequisites.

## Status

E1 through E3 are complete and approved on hosted x86_64 AROS. E3 adds shared Request dispatch, bounded asynchronous execution and native Exec completion for ncnn and the C SNN/LIF backend. E4 is complete and approved on hosted x86_64, with the experimental static CPU language backend and bounded partial results. The SDK API and ABI remain experimental.

## Optional inference services

A future optional E7 service layer may expose selected inference capabilities through OpenAI-compatible, Ollama-compatible and Anthropic-compatible HTTP APIs, while keeping the native runtime independent of network protocols. See the [E7 roadmap](docs/roadmap.md#e7--inference-services-and-api-interoperability-optional). Optional audiovisual workflow execution and a bounded ComfyUI-compatible subset are also future research targets. This is planned research, not implemented API compatibility.

## Principles

- Reuse existing AROS graphics, Vulkan, Exec, OOP and HIDD infrastructure where evidence supports it.
- Keep hardware-specific drivers separate from inference runtimes.
- Treat capabilities, memory ownership, asynchronous completion, cancellation, isolation and recovery explicitly.
- Do not assume all accelerators support programmable kernels, coherent memory or preemption.
- Validate inference on supported backends; use representative software, GPU and virtual compute experiments as evidence where feasible. Physical accelerator coverage is not a release gate.
- Consider x86, ARM and m68k constraints without promising equal hardware support.

## Documentation

- [Vision](docs/vision.md)
- [Scope decision](docs/adr/0001-inference-first.md)
- [Architecture](docs/architecture.md)
- [Roadmap and research backlog](docs/roadmap.md)
- [Research references](docs/references.md)
- [E1 source audit](AI_context/research/2026-12-07-e1-source-audit.md)
- [E1 backend viability report](AI_context/research/2026-12-07-e1-viability.md)
- [Reproducibility of external AROS ports](docs/aros-port-reproducibility.md)
- [Build and validate E1](docs/build-e1.md)
- [E1 implementation and acceptance report](AI_context/research/2026-12-07-e1-implementation.md)
- [Build and validate experimental E2](docs/build-e2.md)
- [E3 experimental SDK and lifecycle](docs/e3-experimental.md)
- [E3 asynchronous execution proposal](docs/e3-async-proposal.md)
- [E4 experimental SDK and build](docs/e4-experimental.md)
- [E4 language integration proposal](docs/e4-language-proposal.md)
- [Post-E1 priorities for review](docs/post-e1-priorities.md)
- [Experimental benches](docs/test-benches.md)
- [Current state](AI_context/current_state.md)

License: MIT (see LICENSE).
