# Reference architecture research — 2026-12-07

## Verified documentation findings
- Linux ACCEL: https://docs.kernel.org/accel/introduction.html — shares DRM infrastructure while exposing specialized accelerators separately from graphics devices. Drivers retain hardware-specific runtime/compiler stacks. Combined graphics/accelerator device interfaces may use coordinated auxiliary drivers. This supports reuse and coordinated ownership, not a universal kernel inference API.
- DRM guide: https://docs.kernel.org/gpu/ — memory objects (GEM/TTM), synchronization and scheduling are reusable design references. Long-running compute guidance https://docs.kernel.org/gpu/drm-compute.html highlights non-preemptible workloads and resource pressure; cancellation cannot imply immediate hardware quiescence.
- ONNX Runtime architecture: https://onnxruntime.ai/docs/reference/high-level-design.html — execution providers advertise supported graph portions and allocators; graph partitioning enables heterogeneous execution. CPU fallback is a runtime policy, not a driver guarantee. Provider-specific compiled artifacts require compatibility checks: https://onnxruntime.ai/docs/execution-providers/EP-Context-Design.html.

## AROS hypotheses, not verified implementation
Compare native Exec/HIDD/OOP ownership and completion against these references. Keep runtime capability discovery distinct from hardware enumeration. A GPU may accept kernels, a neural accelerator may accept compiled graphs; avoid forcing either into the other's abstraction. PoC should test buffer lifetime, unsupported capabilities, delayed completion, cancellation and device loss. Use CPU/Vulkan and a virtual or mock graph backend to challenge the design; physical hardware is optional until justified. No claim that Linux isolation or DMA mechanisms exist in AROS.

Next: pinned AROS source audit (0001), runtime comparison (0002), native architecture and Linux comparison (0004/0010). No source audit or runtime experiment completed in this note.

## Follow-up — 2026-12-25

See the [AROS compute subsystem research checkpoint](2026-12-25-aros-compute-subsystem.md) for subsequent source-reviewed developments, partial materialization of these hypotheses and outstanding validation. The December 7 findings and their historical scope remain unchanged.
