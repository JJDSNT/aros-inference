# AROS Inference

Native inference infrastructure for AROS, supported by research and architectural proofs of concept for heterogeneous computing.

The project investigates CPU, GPU, NPU, TPU, FPGA and virtual accelerators, separating general compute infrastructure from model execution. It is independent of aros-agents and aros-mcp, while allowing future integration.

The production target is the inference layer (`inference.library`). The compute layer is explicitly limited to research, reference architecture and bounded PoCs; a production compute subsystem is out of scope.

## First functional delivery (E1)

An experimental disk-loadable `inference.library`, CPU backend, SDK declarations and independent CLI executing a small trained neural network locally on AROS. See [E1 acceptance criteria](docs/first-delivery.md). Compute PoCs are parallel research, not prerequisites.

## Status

Research phase (M0). No implementation, stable API, ABI, hardware support or performance claims yet.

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
- [Experimental benches](docs/test-benches.md)
- [Current state](AI_context/current_state.md)

License: MIT (see LICENSE).
