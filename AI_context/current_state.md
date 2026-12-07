# Current state — 2026-12-07

M0 research initialization. No implementation or tests. README, MIT license, architecture hypotheses, roadmap, references and proposed benches establish scope.

Scope clarified: functional inference infrastructure is the production target; compute is research/reference architecture/PoC only. ADR 0001, vision, AGENTS.md and research synthesis record this decision. No production compute or physical NPU release gate.

First functional delivery E1 is inference.library (ISSUE-0014), with CPU backend, independent CLI and real trained model. See docs/first-delivery.md. Prioritize ready ISSUE-0002 and ISSUE-0005; no backend selected yet.

Parallel research: ISSUE-0001 audit of current AROS source at a pinned commit. Confirm actual Vulkan loader, NVK/Lavapipe availability by architecture, compute queue and pipeline support, shader toolchain, buffer mapping and synchronization. Separate source evidence from runtime evidence. Investigate existing ownership and graphics coexistence before proposing new HIDDs or devices.

Compute PoCs do not block E1. The reference survey is documentation evidence only; no builds or tests executed.

Open risks: hardware availability, proprietary firmware/runtime, AROS memory protection and DMA, SDK portability, virtual accelerator maintenance. No public ABI decisions. No hardware purchase required for initial research.

Multimodal/generative architecture research added: diffusion and autoregressive execution challenge the future interface. E1 remains unchanged; no runtime port or new implementation issue authorized by this survey.
