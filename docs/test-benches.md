# Proposed test benches

B0 CPU reference: deterministic vector/matrix fixtures, numerical tolerances and endian checks.
B1 software Vulkan: enumerate devices and compute queues, dispatch SPIR-V, read back and compare. Verify actual software device identity.
B2 physical GPU: same fixtures, verify device identity and actual GPU execution; graphics coexistence, memory pressure and cleanup.
B3 virtual accelerator: explicit queue and interrupt contract, delayed completion, reset, cancellation, malformed requests and device loss. Simulation does not establish physical performance or DMA safety.
B4 integrated NPU: choose after source/licensing audit; graph compilation, supported operators, precision, memory and multi-client behavior.
B5 external accelerator: PCIe/USB discovery, disconnect and in-flight lifetime.

Record source revision, SDK, architecture, device/driver/firmware, configuration, raw output and pass criteria. Distinguish host tests, AROS hosted, emulated and native hardware. No bench has been executed yet. Stop on crashes or stalls; rerun only invalidated evidence.

Inference acceptance uses supported backends, model/session lifecycle, numerical correctness and error handling. B1–B5 are supporting compute research/PoC benches, not mandatory hardware coverage or production compute certification. A mock graph backend may validate interface semantics without claiming hardware acceleration.

E1 acceptance bench: independent CLI opens disk-loadable inference.library on AROS hosted x86_64, loads trained model, queries metadata, creates session, executes CPU inference, compares independent golden outputs, releases resources. Test repeated lifecycle, invalid input/model, allocation failure, independent clients and busy expunge. Record binary/peak memory/time; probe m68k feasibility. See docs/first-delivery.md.
