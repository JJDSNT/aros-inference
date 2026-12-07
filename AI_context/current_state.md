# Current state — 2026-12-07

M0 research initialization. No implementation or tests. README, MIT license, architecture hypotheses, roadmap, references and proposed benches establish scope.

Scope clarified: functional inference infrastructure is the production target; compute is research/reference architecture/PoC only. ADR 0001, vision, AGENTS.md and research synthesis record this decision. No production compute or physical NPU release gate.

Next: ISSUE-0001 audit of current AROS source at a pinned commit. Confirm actual Vulkan loader, NVK/Lavapipe availability by architecture, compute queue and pipeline support, shader toolchain, buffer mapping and synchronization. Separate source evidence from runtime evidence. Investigate existing ownership and graphics coexistence before proposing new HIDDs or devices.

Also start ISSUE-0002 runtime comparison independently of compute PoCs.

Open risks: hardware availability, proprietary firmware/runtime, AROS memory protection and DMA, SDK portability, virtual accelerator maintenance. No public ABI decisions. No hardware purchase required for initial research.
