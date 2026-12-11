# Computer vision research

Preliminary research; no new native vision model or OpenCV build qualified here.

Existing evidence: [fixed graph format](fixed-graph-experimental.md) has a sequential FP32 graph, 1 MiB model, 16,384 tensor values, 32 layers and 128 KiB evaluation allocator. These bounds are not adequate for many modern visual models. The existing named tensor ORT interface is a promising starting point; audit actual supported types, shapes, operators, dynamic outputs and synchronous/asynchronous contracts before changing ABI. See [public header](../include/libraries/inference.h) and [architecture](architecture.md).

Candidate models (not selected): MobileNetV3 classification, NanoDet detection, PP-HumanSeg segmentation, YuNet/SCRFD face detection, SFace/MobileFaceNet embeddings, MiniFASNet presentation attack detection. Audit exact pinned artifacts, training provenance, redistribution rights, operators, preprocessing, numerical parity, latency and memory. Code licenses do not establish weight rights. SFace and InsightFace weights require particular provenance review.

References: [OpenCV Zoo](https://github.com/opencv/opencv_zoo), [ncnn](https://github.com/Tencent/ncnn), [ONNX Runtime](https://github.com/microsoft/onnxruntime), [InsightFace](https://github.com/deepinsight/insightface), [Silent Face Anti-Spoofing](https://github.com/minivision-ai/Silent-Face-Anti-Spoofing), [Howdy](https://github.com/boltgolt/howdy), [NIST FRTE/FATE](https://www.nist.gov/programs-projects/face-recognition-technology-evaluation-frte).

AROS UVC evidence: upstream [#2274](https://github.com/aros-development-team/AROS/pull/2274), [#2275](https://github.com/aros-development-team/AROS/pull/2275), [#2286](https://github.com/aros-development-team/AROS/pull/2286). Use public VHI rather than internal UVC methods; audit current headers and device lifetime. IR enumeration is not evidence of emitter control or secure liveness. Do not duplicate Terminills' driver work.

[OpenCV research](opencv-research.md) is a subordinate research topic. CV0 must pin source revisions and produce operator/license/resource matrices before model selection.
