# Generative and multimodal inference — 2026-12-07

Documentation findings:
- https://github.com/leejet/stable-diffusion.cpp/blob/master/README.md describes a C/C++ ggml-based runtime supporting image and video generation, including SDXL, FLUX and Wan families. Shared ggml ancestry with llama.cpp is a reuse opportunity, not proof of compatible revisions, ABI or shared allocations.
- https://huggingface.co/docs/diffusers/using-diffusers/write_own_pipeline separates model prediction, iterative scheduler updates and decoding.
- https://huggingface.co/docs/diffusers/en/using-diffusers/schedulers describes configurable denoising schedules.
- https://huggingface.co/docs/diffusers/using-diffusers/callback documents step callbacks, previews and interruption; semantics vary by pipeline.

Architectural hypotheses: distinguish tensor execution, generative requests and optional multi-model pipelines. Support typed inputs/outputs, model-specific options, opaque intermediate state, optional progress/partial results, bounded queues and cooperative cancellation. A cancellation request is not proof of quiescence; retain buffers until execution stops. Distinguish diffusion scheduler from OS job scheduler. Do not force token semantics onto image/video/audio models or put all preprocessing and workflow orchestration in the native ABI. Agents and MCP remain optional consumers/integration paths. Remote runtime is not a hardware device.

Research candidates: stable-diffusion.cpp, llama.cpp, Diffusers, https://github.com/Lightricks/LTX-Video and https://github.com/comfyanonymous/ComfyUI (pipeline/workflow references, not mandatory ports). LTX support by stable-diffusion.cpp is not established. Audit pinned ggml versions, licenses of code and weights, memory peaks, offload, scalar/endian feasibility and actual backend capabilities before adoption.

After E1, consider a bounded iterative mock and a small trained denoiser experiment with fixed seed/input and reference tolerances, then an image generation runtime if feasible. Test progress, cancellation, partial output ownership, failure cleanup and independent clients. No full diffusion runtime, video generation or async implementation required for E1. No AROS builds or experiments performed in this survey.
