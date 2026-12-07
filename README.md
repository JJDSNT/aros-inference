# AROS Inference

Research and experimental infrastructure for native heterogeneous computing and inference on AROS.

The project investigates CPU, GPU, NPU, TPU, FPGA and virtual accelerators, separating general compute infrastructure from model execution. It is independent of aros-agents and aros-mcp, while allowing future integration.

## Status

Research phase (M0). No implementation, stable API, ABI, hardware support or performance claims yet.

## Principles

- Reuse existing AROS graphics, Vulkan, Exec, OOP and HIDD infrastructure where evidence supports it.
- Keep hardware-specific drivers separate from inference runtimes.
- Treat capabilities, memory ownership, asynchronous completion, cancellation, isolation and recovery explicitly.
- Do not assume all accelerators support programmable kernels, coherent memory or preemption.
- Validate on CPU, software Vulkan, physical GPU and virtual accelerator before freezing interfaces.
- Consider x86, ARM and m68k constraints without promising equal hardware support.

## Documentation

- [Architecture](docs/architecture.md)
- [Roadmap and research backlog](docs/roadmap.md)
- [Research references](docs/references.md)
- [Experimental benches](docs/test-benches.md)
- [Current state](AI_context/current_state.md)

License: MIT (see LICENSE).
