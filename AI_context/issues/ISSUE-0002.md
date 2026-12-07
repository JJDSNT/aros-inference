# ISSUE-0002 — Runtime and tensor backends

Status: E1 backend selection approved. ncnn 20250503 reduced CPU FP32 is used on hosted x86_64. Scalar C is the contingency. See the [E1a evidence](../research/2026-12-07-e1-viability.md).

Scope: Compare ncnn, ggml, IREE, ONNX Runtime, OpenVINO and PJRT: model formats, operators, build dependencies, memory, licensing and AROS portability.

Completion: select E1 CPU backend with pinned source, transitive licensing, bounded host/AROS build probes, model format, scalar/endian support, dependency and memory assessment. Prioritize ncnn, ggml and IREE runtime-only probes; compare generated C/reference backend if blocked. No mandatory full runtime port. Record model provenance and independent golden outputs. See docs/first-delivery.md and AI_context/research/2026-12-07-inference-library.md.

Follow ADR 0001 and AGENTS.md. Record exact source revisions, evidence, limitations and licensing. Compute work is research/reference architecture/PoC; inference is the functional delivery target. No unrelated upstream changes.

Compare ggml reuse prospects across llama.cpp and stable-diffusion.cpp, including revision and license compatibility. This is a future backend survey, not an E1 selection gate.
