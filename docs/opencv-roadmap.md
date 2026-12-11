# OpenCV sub-roadmap

Parent: [Computer vision CV0–CV15](computer-vision-roadmap.md). Status: planned, not activated. OpenCV is a first-class computer vision technology topic, not an independent E6 delivery. Preserve independent use by other AROS applications.

| Stage | Scope and evidence |
|---|---|
| OC0 | Pin version and toolchain; core static build, matrix arithmetic, allocation and native numerical tests. |
| OC1 | imgproc/imgcodecs: color, resize, transforms, codecs, malformed inputs and parity. |
| OC2 | features2d, objdetect, calib3d, ml: representative classical vision fixtures. |
| OC3 | dnn: model import, named outputs, FaceDetectorYN/FaceRecognizerSF and comparison with ORT/ncnn. |
| OC4 | video/videoio: tracking, optical flow, direct VHI adapter then evaluate native VideoCapture backend. |
| OC5 | highgui and desktop integration: evaluate Intuition/Zune, events and independent SDK packaging. |

Investigate photo, stitching and other modules as future coverage; no claim of full upstream parity. Qualify incrementally by architecture, record dependency and licensing manifests, reproducible recipes and native regressions. A candidate location is ports/opencv/ following existing port conventions. Packaging and version remain evidence-driven. Full OC5 is not a prerequisite for biometric login.

[Research](opencv-research.md)
