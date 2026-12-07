# Architecture — working hypotheses

Separate model execution (model preparation, tensor operators, sessions and runtime selection) from general compute (discovery, capabilities, contexts, memory, queues, completion and recovery). Remote inference is a runtime backend, not a local hardware driver.

Target AROS library: inference.library for model services (E1 experimental delivery). Candidate lower-layer mappings: compute.library for generic compute if needed; compute.device for asynchronous Exec I/O if justified; HIDD/OOP for hardware abstraction; resource only for shared arbitration or registry if required. None is an accepted ABI. Vulkan may already provide much of the GPU compute path; do not introduce a competing driver or duplicate ownership of hardware.

## Scope and maturity
Inference is the functional production target. Compute is a reference architecture and bounded PoC, not a stable API or production subsystem. See [ADR 0001](adr/0001-inference-first.md). Prefer direct existing runtime/backend integration where appropriate; a generic compute layer is not mandatory on the inference execution path.

## E1 inference boundary
Use opaque model/session/request lifetimes, discoverable model formats and backend capabilities, typed tensor metadata and explicit ownership. Delegate model parsing and execution to backend. Do not freeze an operator catalog or require universal graph IR. Start with synchronous CPU inference; consider async semantics before extending the interface. Keep generative token streaming and sampling optional. See [first delivery](first-delivery.md) and [reference survey](../AI_context/research/2026-12-07-inference-library.md).

## Contracts to investigate
- Capability negotiation: operator graphs versus programmable kernels, formats, precision, memory domains, queue limits and optional features.
- Ownership: explicit context, buffer and job lifetimes; alignment, DMA mapping, cache coherence, address width, overflow and quotas.
- Asynchronous completion: signals/message ports, fences, deadlines, cancellation versus actual device quiescence; never free in-flight buffers prematurely.
- Multi-client scheduling: fairness, backpressure, graphics coexistence, reset scope and fault containment.
- Device discovery and removal: integrated SoC, PCIe, USB and virtual devices; distinguish device loss from job failure.
- Security: AROS shared address space does not imply Linux-style process isolation. Establish actual DMA/IOMMU and trust boundaries; do not claim isolation without evidence.
- Portability: x86/ARM/m68k, endian and pointer width, optional acceleration, CPU fallback only when semantically valid.

## Decision gates
Audit AROS source at a pinned revision; demonstrate CPU inference and investigate Vulkan compute; compare graph-oriented and virtual accelerator designs using bounded PoCs where feasible. Document ownership and failure semantics before stabilizing inference interfaces. Do not gate inference delivery on production compute or physical NPU support. Keep third-party licensing and firmware constraints explicit. No code imported at initialization.

## Multimodal and generative evolution
Distinguish tensor execution, optional generative requests and multi-model pipelines. Do not assume token-only outputs or single-step execution. Diffusion requires model-specific scheduling, latent state and optional progress/cancellation; keep these extensible and separate from OS scheduling. See [generative research](../AI_context/research/2026-12-07-generative-inference.md). E1 remains synchronous CPU inference.
