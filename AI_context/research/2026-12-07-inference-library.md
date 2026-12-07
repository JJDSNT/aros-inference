# Inference library references — 2026-12-07

Documentation survey, not pinned source audit or AROS build evidence.

- Android NNAPI: https://developer.android.com/ndk/guides/neuralnetworks — model, compilation, memory and execution objects; synchronous and asynchronous execution. https://developer.android.com/ndk/guides/neuralnetworks/migration-guide explains Android 15 deprecation and need for independently updatable runtimes. Lesson: do not freeze an exhaustive operator catalog or runtime-specific graph format into the OS ABI.
- ONNX Runtime C API: https://onnxruntime.ai/docs/get-started/with-c.html — reference for session/value/provider boundary. Investigate reduced builds and platform dependencies before considering a port.
- OpenVINO: https://docs.openvino.ai/2025/openvino-workflow/running-inference/inference-request.html — prepared model and request lifecycle, device selection and async design reference. No commitment to port.
- IREE: https://iree.dev/reference/bindings/c-api/ — compiler/runtime separation, VM/HAL, instance/session/call; CPU bare-metal and Vulkan deployment references. Investigate offline compilation and runtime-only footprint.
- ncnn: https://github.com/Tencent/ncnn — C++ runtime with C API, CPU/Vulkan, explicit allocators, offline model conversion, no declared mandatory third-party runtime dependencies. Prioritize a scalar CPU build probe; inspect C++ runtime, threading, endian, file format and SDK assumptions.
- ggml: https://github.com/ggml-org/ggml — MIT tensor library, candidate CPU backend and future LLM integration; tensor library alone is not a universal model loader.

Candidate order for cheap feasibility probes: ncnn, ggml, IREE runtime-only; compare ONNX Runtime reduced build and OpenVINO as architecture references. Also consider generated C or a small scalar reference backend as fallback, with explicit supported model subset. This is a hypothesis, not a selection. Pin source and transitive licenses; compare compiler requirements, allocations, threading, endian, pointer width, model preparation, reproducible output, binary and peak memory. A C API does not imply a C-only implementation or AROS compatibility.

Architecture recommendation: native library owns opaque model/session/request handles and lifecycle; backend owns execution and model-specific parsing. Separate tensor inference from optional tokenization, sampling, streaming generation and KV cache extensions. Avoid mandatory universal graph IR, automatic fallback or cross-backend graph partitioning in E1. Keep model/runtime formats discoverable and versioned.
