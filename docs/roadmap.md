# Roadmap

All milestones are proposed, not commitments or completed work. Inference is the delivery track; compute milestones are supporting research/PoCs and may proceed in parallel. See [ADR 0001](adr/0001-inference-first.md).

| Milestone | Goal |
|---|---|
| M0 | Source audit, references, licensing and architectural alternatives |
| M1 | CPU reference and numerical fixtures |
| M2 | Vulkan compute proof on software and physical GPU where available |
| M3 | Compute reference architecture and bounded PoC |
| M4 | Virtual accelerator PoC and fault injection |
| M5 | Existing inference runtime integration |
| M6 | Experimental native inference interface |
| M7 | Optional physical NPU backend feasibility/PoC |
| M8 | Multi-client execution, robustness and resource management |
| M9 | Optional aros-agents integration |
| M10 | Inference API/ABI review after evidence |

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

Start with 0001 and 0002 in parallel; use 0010, 0004, 0008 and 0007 to challenge compute assumptions. CPU inference and runtime integration need not wait for compute PoCs. Close compute issues with documented evidence and limitations, not production drivers. No stable inference ABI until relevant experimental gates pass. IDs are internal research identifiers, not GitHub issue numbers.
