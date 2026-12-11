# OpenCV research

Candidate upstream: [OpenCV](https://github.com/opencv/opencv), [build configuration](https://docs.opencv.org/4.x/db/d05/tutorial_config_reference.html), [face detection and recognition](https://docs.opencv.org/4.x/d0/dd4/tutorial_dnn_face.html). Compare maintained 4.x and available 5.x releases against the qualified central SDK and compiler; pin only after compatibility review. No modern AROS port has been conclusively identified; audit AROS/AmigaOS/MorphOS sources before duplicating work.

Initial experiment: static CPU-only CMake build with BUILD_LIST=core,imgproc,imgcodecs; disable optional OpenCL, IPP, TBB, OpenMP, FFmpeg, GStreamer, V4L, Python bindings and GUI dependencies as appropriate. Audit platform detection, C++ exceptions, atomics, threads, clocks, filesystem, alignment, endian, SIMD and bundled codec licenses. This is an untested configuration, not a build recipe. Use existing reproducible port conventions and host/native fixtures.

Compare OpenCV DNN with ORT/ncnn on pinned models; evaluate cv::Mat interoperability and copy costs. FaceDetectorYN and FaceRecognizerSF are reference APIs, not authentication systems. Direct VHI buffer integration precedes any videoio backend proposal. Keep OpenCV independently usable; no mandatory dependency in the inference core. See [OC0–OC5](opencv-roadmap.md).
