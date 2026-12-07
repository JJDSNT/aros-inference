# ISSUE-0001 — AROS GPU/GPGPU and Vulkan infrastructure assessment

Status: ready (research only).

Audit pinned AROS master and relevant ports/build dependencies. Identify loader and driver entry points, supported architectures, physical device enumeration, compute queues, SPIR-V pipeline creation, memory mapping, synchronization, error paths and graphics ownership. Identify minimum headless compute proof and software/physical bench prerequisites. Compare OpenCL/Gallium only where actual source evidence warrants it.

Deliver a source-linked report with confirmed facts, unknowns, licensing/build blockers and proposed minimal experiments. Do not implement drivers, freeze ABI or claim acceleration from graphics support alone. No unrelated changes to AROS upstream.

Scope: supporting compute research under ADR 0001. Closure requires a pinned source report and feasible PoC plan, not a production GPU driver or a stable compute ABI. Report unavailable hardware as a limitation, not a blocker for CPU inference.
