# Architecture — working hypotheses

Separate model execution (model preparation, tensor operators, sessions and runtime selection) from general compute (discovery, capabilities, contexts, memory, queues, completion and recovery). Remote inference is a runtime backend, not a local hardware driver.

Candidate AROS mappings: inference.library for model services; compute.library for generic compute if needed; compute.device for asynchronous Exec I/O if justified; HIDD/OOP for hardware abstraction; resource only for shared arbitration or registry if required. None is an accepted ABI. Vulkan may already provide much of the GPU compute path; do not introduce a competing driver or duplicate ownership of hardware.

## Contracts to investigate
- Capability negotiation: operator graphs versus programmable kernels, formats, precision, memory domains, queue limits and optional features.
- Ownership: explicit context, buffer and job lifetimes; alignment, DMA mapping, cache coherence, address width, overflow and quotas.
- Asynchronous completion: signals/message ports, fences, deadlines, cancellation versus actual device quiescence; never free in-flight buffers prematurely.
- Multi-client scheduling: fairness, backpressure, graphics coexistence, reset scope and fault containment.
- Device discovery and removal: integrated SoC, PCIe, USB and virtual devices; distinguish device loss from job failure.
- Security: AROS shared address space does not imply Linux-style process isolation. Establish actual DMA/IOMMU and trust boundaries; do not claim isolation without evidence.
- Portability: x86/ARM/m68k, endian and pointer width, optional acceleration, CPU fallback only when semantically valid.

## Decision gates
Audit AROS source at a pinned revision; demonstrate CPU reference and Vulkan compute; compare at least one graph-oriented accelerator and one virtual device; document ownership and failure semantics; only then choose native interfaces. Keep third-party licensing and firmware constraints explicit. No code imported at initialization.
