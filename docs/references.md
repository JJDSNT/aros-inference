# Research references

Starting points, not a completed source audit. Pin versions, inspect licenses and record exact evidence before adopting any component.

| Reference | Research question |
|---|---|
| [AROS source](https://github.com/aros-development-team/AROS) | Existing Vulkan, Mesa, graphics, Exec, OOP, PCI and DMA interfaces |
| [Vulkan specification](https://registry.khronos.org/vulkan/specs/latest/html/vkspec.html) | Compute queues, buffers, synchronization and capabilities |
| [Mesa NVK](https://docs.mesa3d.org/drivers/nvk.html) | NVIDIA Vulkan driver |
| [Linux compute accelerators](https://docs.kernel.org/accel/introduction.html) | DRM reuse and accelerator device model |
| [AMD XDNA](https://docs.kernel.org/accel/amdxdna/index.html) | Contexts, scheduling and memory |
| [Intel NPU driver](https://github.com/intel/linux-npu-driver) | Kernel/user-space boundary |
| [Radxa Orion O6](https://docs.radxa.com/en/orion/o6) | CIX heterogeneous ARM SoC |
| [CIX Linux](https://github.com/cixtech/cix-linux-main) | Driver and firmware dependencies |
| [Rockchip RKNN](https://github.com/airockchip/rknn-toolkit2) | Model preparation and runtime split |
| [NVDLA virtual platform](https://nvdla.org/vp.html) | Register-level simulation |
| [virtio-accel proposal](https://microperceptron.github.io/virtio-accel/) | Experimental virtual accelerator, not assumed ratified |
| [HailoRT](https://github.com/hailo-ai/hailort) | External PCIe accelerator |
| [Coral libedgetpu](https://github.com/google-coral/libedgetpu) | USB accelerator runtime |
| [ggml Vulkan backend](https://github.com/ggml-org/llama.cpp/tree/master/ggml/src/ggml-vulkan) | Existing tensor compute integration |
| [ONNX Runtime](https://onnxruntime.ai/docs/execution-providers/) | Execution provider abstraction |
| [OpenXLA PJRT](https://openxla.org/xla/pjrt) | Portable runtime interface |
| [IREE](https://iree.dev/) | Compiler/runtime separation |

No assertion that these components build or run on AROS. Hardware availability, firmware redistribution, SDK compatibility and licenses remain open.

## Additional architecture references
- [DRM developer guide](https://docs.kernel.org/gpu/)
- [Long-running compute](https://docs.kernel.org/gpu/drm-compute.html)
- [ONNX Runtime architecture](https://onnxruntime.ai/docs/reference/high-level-design.html)
- [Research synthesis](../AI_context/research/compute-accelerators.md)

## Inference library references
- [NNAPI architecture](https://developer.android.com/ndk/guides/neuralnetworks) and [migration rationale](https://developer.android.com/ndk/guides/neuralnetworks/migration-guide)
- [ONNX Runtime C API](https://onnxruntime.ai/docs/get-started/with-c.html)
- [OpenVINO inference requests](https://docs.openvino.ai/2025/openvino-workflow/running-inference/inference-request.html)
- [IREE C API](https://iree.dev/reference/bindings/c-api/)
- [ncnn](https://github.com/Tencent/ncnn)
- [ggml](https://github.com/ggml-org/ggml)
- [E1 reference survey](../AI_context/research/2026-12-07-inference-library.md)

## Generative inference
- [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp)
- [Diffusers pipelines](https://huggingface.co/docs/diffusers/using-diffusers/write_own_pipeline)
- [Diffusers callbacks](https://huggingface.co/docs/diffusers/using-diffusers/callback)
- [LTX-Video](https://github.com/Lightricks/LTX-Video)
- [ComfyUI](https://github.com/comfyanonymous/ComfyUI)
- [Research synthesis](../AI_context/research/2026-12-07-generative-inference.md)
