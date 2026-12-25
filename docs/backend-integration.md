# Backend integration and qualification guide

Status: engineering guidance, 2026-12-18. Applies to new inference engines, extensions to existing engines (execution providers/devices), upgrades and external AROS ports. It does not activate deferred roadmap work, reopen qualified profiles or freeze the SDK/ABI. See [architecture](architecture.md), [heterogeneous compute](heterogeneous-compute.md), [build](build.md) and [roadmap](roadmap.md).

## 1. Responsibility and integration boundaries

- An engine/backend owns model parsing, operator execution, graph partitioning, kernel scheduling, device-specific allocators and transfers. An ONNX Runtime execution provider (EP), for example, extends that engine; it is not automatically another public Inference backend.
- inference.library owns capability discovery, model/session/request handles, admission policy, resource lifetime, bounded dispatch, cancellation/completion, and reporting actual execution placement where available. Reuse the existing native contracts and prefer thin adapters rather than a second inference engine or a universal graph IR. No mandatory compute.library or HTTP/service layer.
- Keep model semantics independent of device selection; distinguish execution preference from strict requirement, requested from effective provider, and engine capability from qualified model/platform combinations. Never silently satisfy a strict GPU request with CPU fallback. Make permitted fallback observable.
- Keep standalone engine use and CPU-only library profiles functional. Do not make Passarela, Agents, MCP or network services dependencies of local inference. Preserve direct MODELS: paths, and retain optional managed-artifact leases for all possible deferred reads.
- Preserve [out-of-core compatibility](architecture.md#preserve-out-of-core-execution-as-an-architectural-option): a loaded Model need not contain all weights in RAM; keep storage, logical size, resident working set and device buffers distinct. Retain endianness independence, checked sizes/offsets, native ownership and explicit feature support. Do not expose private engine pointers or assume host-addressable device memory.
- Reuse upstream implementations and ports where practical; maintain a small, reviewable AROS adaptation. Avoid unnecessary copies, global serialization or eager allocation introduced by wrappers. Preserve existing synchronization until alternative concurrency is proven safe; cancellation is not device quiescence.

### Transitional global execution serialization

The current inference.library uses a shared execution gate across backend execution (see [E3 architecture](architecture.md#e3-asynchronous-execution)). This is a provisional safety constraint of the present implementation, **not a long-term architecture requirement or a capability limitation of every engine**. Do not encode global serialization into new backend contracts, public capability semantics or the stable ABI. Preserve the existing gate until concurrency is qualified; an external GPU port alone does not authorize its removal.

The intended evolution is safe concurrent execution across independent sessions, backends and devices where the participating runtime, driver, resources and ownership contracts permit it. Preserve per-session ordering and state isolation where required; choose synchronization granularity only after evidence. Qualify runtime thread safety, shared allocators/device contexts, admission quotas, cancellation, in-flight buffer lifetime, driver quiescence, module lifetime, fairness, failure recovery and concurrent mixed CPU/GPU workloads before relaxing the gate. Do not promise simultaneous execution on targets that must serialize internally.

Measure uncontended wrapper overhead separately from waiting at the current global gate. In concurrent benchmarks report queue/gate wait, active execution, throughput scaling, tail latency and actual overlap/device placement; compare equivalent concurrency and resource budgets with direct-engine controls. Record the global gate as a baseline limitation, not intrinsically necessary wrapper overhead. No gate removal, scheduling design or additional Express delivery is authorized by this guidance.

## 2. Integration workflow

| Gate | Required work and evidence |
| --- | --- |
| B0 — Intake | Identify engine/provider, exact upstream revision and external port provenance, license/notices, source/build access, patches, SDK/toolchain, target (native or hosted), dependencies, features, constraints and maintenance path. Separate screenshots/reported claims from reproducible evidence. |
| B1 — Reference | Establish a direct engine control on the reference host and, where applicable, an existing AROS port. Pin model and input digests, settings, outputs, platform and metrics. Keep the original control runnable without inference.library. |
| B2 — Port and reproducibility | Integrate verified source acquisition, dependency locks, patches and explicit platform/profile targets into the existing build; separate host tools from target binaries. Use exact matched SDK/runtime, preserve licenses, test clean/incremental builds. Optional acceleration must not become an unconditional CPU build dependency. |
| B3 — Native standalone | Run the exact control on AROS; validate numerical outputs and actual provider/device execution. Capture logs, profile/trace, timing and memory. Test repeated create/run/destroy, failure cleanup, signal/task/handle lifetime. Label hosted versus bare-metal and software versus physical device acceleration. |
| B4 — Thin adapter | Map the validated engine to existing Model/Session/Request and typed tensor contracts; reuse adapters when adding an EP. Expose capability and actual target information without unnecessary ABI changes. Keep backend-specific policy and internal allocations inside the engine. Review FFI, ownership, CRT, thread/worker lifecycle and module unload. |
| B5 — Matched qualification | Run standalone and integrated controls using matched builds, model and workload; compare outputs and measure wrapper overhead (section 3). Exercise sync and async separately, resource admission, backpressure, cancellation, errors, device loss where applicable, concurrency and cleanup. |
| B6 — Acceptance | Publish precise qualified scope, commands, pinned artifacts, raw evidence, limitations, performance deltas and regressions. Update build/docs/capabilities only after evidence and owner acceptance. Leave untested configurations explicitly experimental or unsupported. |

Gates are reusable review checkpoints, not a new global milestone numbering or an obligation to implement every accelerator. An existing port can satisfy earlier gates with equivalent evidence; do not repeat work merely for procedure. A provider update should not invalidate existing accepted profiles without a clear migration/regression plan. Implement changes only under the relevant approved roadmap.

## 3. Wrapper overhead and engine performance

A direct standalone control is a permanent reference for each integrated engine/profile, not dead code after integration. Reuse existing native fixtures and build recipes. The main question is the incremental cost of using inference.library while holding the engine and work constant.

### Matched test matrix

For an engine supporting CPU and GPU:

| ID | Path |
| --- | --- |
| A | Direct engine, CPU |
| B | inference.library -> same engine, CPU |
| C | Direct engine, selected GPU/EP |
| D | inference.library -> same engine, same GPU/EP |

Run A/B and C/D with synchronous APIs and equivalent input/output ownership, placement, synchronization and result readiness. Run the asynchronous integrated path separately, with submission, queue wait, execution, partial/result delivery, acknowledgment and terminal completion recorded; compare to a matched direct scheduling control if making an async-wrapper attribution. Do not subtract a synchronous baseline from asynchronous submit-only time.

For measured latency t in a given phase:

- CPU wrapper delta = tB - tA; percent = 100 * (tB - tA) / tA.
- GPU wrapper delta = tD - tC; percent = 100 * (tD - tC) / tC.
- GPU speedup direct = tA / tC; integrated = tB / tD.
- Report absolute deltas in microseconds (or suitable units), percentages and uncertainty. A negative/noise-level delta is not proof of a speedup; repeat and report measurement resolution. For throughput report each rate and the corresponding relative loss separately (not the latency formula).

Use same exact engine/provider/driver revisions, compiler flags, model/input digests, optimized graph and operators, device, session options, threads, batch/shape, graph-capture/cache and validation settings, buffer placement and copies, result-readback contract and warm-up. Prefer controls built from the same prepared engine artifacts and configuration. If standalone and integrated linking or environment differ, document it and do not attribute the entire delta to the wrapper. Verify matching effective placement and outputs before comparing. No network, GUI rendering, model downloads or unrelated pre/postprocessing in timed intervals unless explicitly benchmarking the full application.

- **Cold path:** separately time library/module open, model load, session/device creation, graph compilation/first run and teardown. Use fresh processes/boots and verified cache state as appropriate.
- **Warm path:** reuse model/session and input/output buffers when supported. Warm up until stable, interleave or alternate matched runs to control drift; run multiple independent repetitions with sample counts and workload specified. A suggested initial protocol is 20 warm-ups and at least 100 measured requests per configuration, adjusted to convergence and workload cost. Measure with a qualified monotonic timer, verify its granularity, amplify sub-resolution work by batches of calls and avoid printing in the timed loop. Report median, p95, p99 only when sample size supports it, range/variation and raw samples. Measure throughput independently for equivalent work.
- **Device completion:** wall-clock timing must include actual completion and required output visibility, not just GPU command submission. GPU timestamps are supplementary. Run ordinary end-to-end wall timings without tracing overhead, and separate instrumented profiling runs to attribute costs.
- **Memory and copies:** capture peak and steady guest RAM, device/VRAM usage where observable, incremental session/model costs, buffer copies/transfers and retained allocations before/after cycles. Distinguish shared/unified memory from dedicated heaps; do not double count or claim unknown device usage. Compare host-visible results with host-visible results; separately qualify device-resident I/O where both paths can expose an equivalent contract. Retain current caller-owned buffer contract; no speculative zero-copy ABI.
- **Scheduling:** separately quantify dispatch/validation, locks/gate wait, queue wait, execution, buffer allocation/copy and notification/ack costs if instrumentable. Measure uncontended single session first; then matched multi-session contention, backpressure, fairness and cancellation. Existing serialization may be safe and necessary until backend thread safety and quiescence are established.
- **Correctness and safety:** compare full output tensors, shape/type and agreed numerical tolerances (not just a top-1 label or softmax sum); deterministic cases may require exact equality. Check resource reclamation after failures and normal exits, initialization/teardown, unsupported models/operators and explicit fallback policy.

Set a workload-specific performance budget after reference evidence. A candidate investigation target is below 1% synchronous warm overhead for representative nontrivial workloads, with an absolute latency budget for small graphs; this is not an accepted universal release gate. Aim for no avoidable extra copies, no silent forbidden fallback and no resource leaks. Preserve needed validation and lifetime safety; explain and profile any significant delta before optimizing.

### Evidence record template

Record: date, commit/source locks, platform/host/native status, SDK/compiler and flags, hardware and driver/provider revisions, qualified model/digest/input digests, shape/precision, execution policy and actual placement, memory/I/O mode, exact commands, warm-up/sample counts, timing boundaries and clock, raw traces and output comparison/tolerance, cold/warm/async tables, absolute/relative wrapper deltas and speedups, memory/copy counts or unknowns, failure and cleanup results, limitations and acceptance decision. Keep reproducible evidence under the existing project research/test organization. Never present illustrative numbers or third-party screenshots as measured project results.

## 4. Concrete case — ONNX Runtime WebGPU on AROS

Status: external demonstration reported to the project owner on 2026-12-18; source, port provenance, exact build environment and independent reproduction not yet obtained. No implementation start or GPU qualification is implied.

The supplied terminal screenshots report AROS x86-64, ONNX Runtime 1.29.1, WebGPU EP via Dawn/Vulkan, SqueezeNet, and two separate runs selecting NVIDIA GeForce RTX 3060 (NVK) and AMD Radeon RX 9060 XT (RADV) respectively. Both logs report 41 kernels assigned to WebGPU and generated JSON profile files. The displayed first output values agree and softmax sum is 1; full numerical equivalence, physical execution independent of the log, performance, simultaneous multi-GPU execution and bare-metal versus hosted status are not yet established. Both runs report an unfreed Exec signal (0x10000), to be diagnosed rather than dismissed. Screenshots alone are not upstream source or a reproducibility record.

Our [pinned ONNX Runtime port](../ports/onnxruntime/README.md) uses 1.20.1, reduced statically linked CPU profiles, with existing standalone controls and native named-tensor binding for STT/TTS. The external demonstration is an integration candidate extending that backend, not a new public runtime or a reason to replace the CPU path.

**2026-12-25 research checkpoint:** the profile filenames date the external runs to December 17, before the December 22 AROS compute HIDD and loader changes. The [source and evidence checkpoint](../AI_context/research/2026-12-25-aros-compute-subsystem.md) records those developments and the open RADV PR #2912. Neither the new registry path nor a relationship between the PR's compatibility-layer wake-signal fix and the reported ORT signal warning has been verified. Reproduce on pinned post-change revisions when authorized; the case status and qualification gates below remain unchanged.

### Case-specific plan (when authorized)

1. Obtain from the author the exact source/fork, revision or patch series, build commands, licenses, Dawn/Mesa/Vulkan/ORT dependency revisions, SDK/toolchain, AROS variant and test model/input/profile files. Identify on-device versus hosted/forwarded GPU execution and driver provenance. Reuse compatible upstream work rather than reverse engineer from screenshots.
2. Compare ORT 1.20.1 with the demonstrated 1.29.1 and relevant upstream WebGPU support. Evaluate an upgrade or a side-by-side reproducibility profile before choosing; verify reduced build/operator/type support, C API compatibility, dependencies, C++/CRT/platform adaptations, static vs plugin registration and ABI/linking constraints. Static WebGPU registration and external Dawn are candidates according to upstream docs; verify exact pinned revision and AROS feasibility, not latest API assumptions. Keep qualified CPU STT/TTS and clean/incremental build controls.
3. Reproduce SqueezeNet as direct native CPU and WebGPU controls using the same new engine/configuration. Pin original external fixture or independently sourced equivalent, and qualify full output comparison, placement/profiling, repeated runs and cleanup. Diagnose the signal leak, device/context teardown, worker quiescence, allocation failures and supported device limits. Verify AMD/NVIDIA individually where available, no claim for missing hardware.
4. Extend the existing ONNX adapter with explicit optional provider/device configuration, capability discovery and effective placement, using current Model/Session/Request and named tensor semantics where possible. Keep CPU default/profile behavior, strict/allowed fallback distinguishable, errors explicit, no duplicated graph partitioning. Device IDs/selection must be validated against actual adapter identity, not assumed identical across engines or runs. No premature public ABI freeze; consider compatible extensions only if justified by evidence.
5. Run the A/B/C/D matrix with SqueezeNet on each available GPU; test cold/warm/sync/async paths separately, compare actual provider execution and outputs, instrument existing resource/dispatch boundaries and track memory/transfer overhead. Review ONNX Runtime I/O Binding and device-resident tensors as a future optimization if the current matched host-buffer contract reveals avoidable transfer costs.
6. Evaluate representative existing ONNX STT/TTS and future vision workloads individually; SqueezeNet passing on GPU does not imply every ONNX operator, dynamic shape, type, or voice model is supported or faster. Exercise backend contention, failure/cleanup and explicit policy in the integrated library. Record unqualified providers/models/platforms as such.
7. Request owner acceptance of optional WebGPU profile and evidence before publishing the capability. Link results to M5/M8/M10 and the existing [heterogeneous-compute acceptance](heterogeneous-compute.md#traceability-and-acceptance), without altering Express/J0/J1 or other delivery priorities.

References:
- [ONNX Runtime native WebGPU Execution Provider](https://onnxruntime.ai/docs/execution-providers/WebGPU-ExecutionProvider.html) — upstream build options, Dawn backends, configuration and usage; verify against pinned revision.
- [ONNX Runtime I/O Binding](https://onnxruntime.ai/docs/performance/tune-performance/iobinding.html) — device input/output placement and transfer costs.
- [ONNX Runtime profiling](https://onnxruntime.ai/docs/performance/tune-performance/profiling-tools.html) — profiling facilities; verify availability on the target build.
- [Dawn](https://dawn.googlesource.com/dawn/) and [Mesa](https://docs.mesa3d.org/) — upstream projects, not yet validated dependencies of our GPU profile.
