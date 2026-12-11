# Computer vision delivery roadmap

Status: planned; implementation not authorized. Parent: [E6 and functional delivery strategy](roadmap.md). Preserve the complete inference scope, including image generation, video generation and multimodal pipelines beyond this delivery. Facial biometric login is the culminating reference application, not the boundary of computer vision.

| Stage | Deliverable and acceptance evidence |
|---|---|
| CV0 | Pin sources, audit model operators, licenses and platform limits; compare candidate backends and OpenCV port feasibility. |
| CV1 | Image/tensor contracts: shape, stride, layout, color, ownership, bounds; malformed-input fixtures. |
| CV2 | Qualify a reduced ONNX Runtime vision profile; compare ncnn and OpenCV DNN; reproducible native builds and numerical parity. |
| CV3 | Native pre/post-processing: resize, color, normalization, affine transforms, NMS; compare against OpenCV. |
| CV4 | Classification with a representative trained model and reference fixtures. |
| CV5 | Object detection with named outputs, coordinates and confidence; numerical and resource tests. |
| CV6 | Segmentation with spatial masks and reference comparisons. |
| CV7 | VHI capture consumer: format negotiation, lifetime, disconnect and replay tests. |
| CV8 | Bounded frame sequences, timestamps, backpressure, stale-frame policy, tracking and temporal inference. |
| CV9 | Coexistence with voice/language, fairness, cancellation, resource admission and measured latency. |
| CV10 | Face detection and landmark alignment with diverse fixtures. |
| CV11 | Face embeddings and one-to-one verification; calibrated thresholds and error measurements. |
| CV12 | Presentation attack detection, RGB/IR capability assessment and spoof/injection tests. |
| CV13 | Enrollment, protected templates, revocation and recovery. |
| CV14 | Native authentication integration after auditing PAM/security/login contracts. |
| CV15 | End-to-end biometric login qualification against [security requirements](facial-authentication.md). |

Numbering is not a rigid dependency order. Classification and segmentation remain scope even when not login prerequisites. No stage is complete merely because a host prototype runs. Record platform-specific build, native execution, numerical parity, memory, latency, failure and regression evidence. Start with qualified hosted x86_64; assess other architectures separately.

## Sub-roadmap

[OpenCV OC0–OC5](opencv-roadmap.md) supports CV0–CV12 as applicable; full OpenCV completion is not a mandatory login dependency. Preserve independent use by AROS applications.

[Research](computer-vision-research.md) · [Architecture](computer-vision-architecture.md)
