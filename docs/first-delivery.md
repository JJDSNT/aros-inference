# E1 — inference.library

First functional delivery: an installable experimental native AROS library, SDK-facing experimental declarations and an independent CLI example (working name inferencetest) executing a real small neural network locally through a CPU backend. No GPU, NPU, remote service, agents or generic compute PoC dependency. E1 is not a stable public ABI or production certification.

## Work sequence
1. E1a: ISSUE-0002 select backend using pinned source, licensing and bounded build probes; ISSUE-0005 draft native ownership contract. Choose a small redistributable trained model and independent golden outputs. Host reference tests.
2. E1b: build CPU backend for AROS and verify numerical results, invalid inputs and allocation failures. Keep host reference separate from AROS evidence.
3. E1c: implement disk-loadable Exec library, open/close/expunge lifecycle, experimental SDK declarations and client linked only against library interface. Audit CRT/C++ initialization and teardown if required; no forced CRT-free rule without evidence.
4. E1d: demonstrate load model, query input/output metadata and backend, create session, bind inputs, execute synchronously, read outputs, release resources and close library. Repeat and test independent clients, busy close/expunge, invalid shape/type/size, malformed/unsupported model and out-of-memory cleanup. No premature free of live objects. Async/cancellation contract considered now, implementation deferred if not required for safe synchronous E1.

## Acceptance
- AROS hosted x86_64 actual execution using OpenLibrary and library vectors, not host-only or statically linked demonstration.
- Small trained model with reproducible provenance/license, fixed inputs and independent golden outputs, documented numeric tolerances; not merely vector addition or a stub.
- CPU backend identity, model format/subset, measured binary size, peak memory and timing, raw logs, exact SDK/source revisions and reproducible build/run instructions.
- Repeated lifecycle and failure tests; no unexplained resource growth or crashes; document concurrency limits and unsupported behavior.
- Probe m68k build and scalar/endian feasibility early; execute where feasible and report limitations. ARM and physical accelerator support are not E1 gates. No hardware purchase required.
- Experimental interface explicitly versioned, no stable ABI claim. No requirement for complete ONNX/GGUF support, LLM generation, dynamic plugins, generic compute implementation or automatic fallback.

E1 closes only after review of actual AROS evidence. Subsequent releases can add runtime coverage, async requests, Vulkan, graph accelerators and optional agents. Compute research remains parallel under ADR 0001.
