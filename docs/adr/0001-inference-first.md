# ADR 0001 — Inference first, compute as architectural PoC

Status: accepted — project scope clarified by owner, 2026-12-07.

Deliver native functional inference infrastructure (candidate inference.library), with runtime/backend integration and eventual reviewed public API/ABI. Compute infrastructure is explicitly in scope as research, reference architecture and bounded experimental PoCs, not as a production subsystem. Reuse existing AROS services and runtimes. A general compute library/device/resource/HIDD may be prototyped if it answers an inference-relevant question; no commitment to ship or stabilize it. Physical NPU ports and complete accelerator coverage are not release gates. A future independent compute project may use the evidence, but is not authorized here.

Alternatives rejected: exclude compute research entirely; make production compute a prerequisite for inference. Both would undermine either architectural evidence or delivery focus.

Acceptance: demonstrate functional inference on supported backends with explicit capability and lifetime contracts; document compute architecture, representative PoC results and limitations. No claim of production readiness without testing. See roadmap for proposed sequencing.
