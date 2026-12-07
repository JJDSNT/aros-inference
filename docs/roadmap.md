# Roadmap

All milestones are proposed, not commitments or completed work.

| Milestone | Goal |
|---|---|
| M0 | Source audit, references, licensing and architectural alternatives |
| M1 | CPU reference and numerical fixtures |
| M2 | Vulkan compute proof on software and physical GPU where available |
| M3 | Experimental compute abstraction |
| M4 | Virtual accelerator and fault injection |
| M5 | Existing inference runtime integration |
| M6 | Experimental native inference interface |
| M7 | Physical NPU backend, subject to feasibility |
| M8 | Multi-client execution, robustness and resource management |
| M9 | Optional aros-agents integration |
| M10 | Public API/ABI review after evidence |

## Research backlog

| ID | Topic | Initial deliverable |
|---|---|---|
| 0001 | AROS GPU/GPGPU and Vulkan | Pinned source audit, compute capabilities, build/run feasibility |
| 0002 | Runtime and tensor backends | ggml, ONNX Runtime, IREE, PJRT comparison and licensing |
| 0003 | Virtual accelerators | NVDLA and virtio-accel feasibility, maintenance and protocol status |
| 0004 | Native compute architecture | Exec, HIDD/OOP, device/resource/library alternatives |
| 0005 | Inference architecture | Model/session/operator contract and backend boundaries |
| 0006 | Agent integration | Optional consumer contract, no dependency on agents |
| 0007 | ARM SoC accelerators | CIX and Rockchip driver/firmware/runtime survey |
| 0008 | x86 NPUs | AMD XDNA and Intel IVPU/Level Zero survey |
| 0009 | External accelerators | Hailo PCIe and Coral USB discovery/lifetime |
| 0010 | Linux accelerator subsystem | DRM reuse, context and scheduling comparison |
| 0011 | Memory and DMA | Ownership, coherence, IOMMU, mapping and limits |
| 0012 | Remote inference | Separate runtime transport, trust and failure semantics |
| 0013 | Scheduling | Multi-client fairness, cancellation and reset semantics |

Start with 0001, 0010 and 0004; use 0008 and 0007 to challenge assumptions. No stable ABI until experimental gates pass. IDs are internal research identifiers, not GitHub issue numbers.
