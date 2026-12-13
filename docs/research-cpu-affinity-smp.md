# Inference CPU affinity and SMP research

Companion reference to the [Sapience compute resource study](https://github.com/JJDSNT/aros-sapience/blob/main/docs/research/cpu-affinity-smp-compute-resources.md).

# CPU affinity, SMP and compute resource management

Status: research reference only, not an approved design, roadmap change or dependency of the current voice increment.

## Evidence and boundaries

The [inference backend](https://github.com/JJDSNT/aros-inference/blob/main/src/language/llama.cpp#L324-L325) explicitly sets n_threads and n_threads_batch to 1. The [build script](https://github.com/JJDSNT/aros-inference/blob/main/build_support/build-llama.sh) disables OpenMP, not necessarily the native GGML pthread pool. The [dispatch qualification](https://github.com/JJDSNT/aros-inference/blob/main/AI_context/research/2026-12-09-worker-dispatch.md) explicitly covers hosted non-SMP x86_64; this is not a runtime measurement of the latest installed image. The [local port patch](https://github.com/JJDSNT/aros-inference/blob/main/tests/e4/aros-static.patch) addresses static registration, mapping and serial tensor validation, not affinity.

At pinned llama.cpp revision a7a98e0fffed794396b3fbad4dcdbbc184963645, [GGML CPU code](https://github.com/ggml-org/llama.cpp/blob/a7a98e0fffed794396b3fbad4dcdbbc184963645/ggml/src/ggml-cpu/ggml-cpu.c#L2496-L2564) has a GNU/Linux affinity/priority implementation and an unsupported-platform fallback returning true without applying either. Verify actual compiler macros and effective masks before claiming AROS support. The pool can also change the invoking thread's settings; do not leak these changes into library clients. The [ORT port](https://github.com/JJDSNT/aros-inference/blob/main/ports/onnxruntime/README.md) documents a one-thread control graph and separates explicit affinity from default thread selection; this does not establish every model's thread count.

[AROS SMP documentation](https://developers.aros.org/fr/documentation/sys-dev/smp.html) describes CPU masks, task affinity and SMP constraints. Investigate KrnGetCPUCount, KrnGetCPUNumber, TASKTAG_AFFINITY, NP_Affinity, SetTaskAffinity and pthread attribute inheritance against the exact SDK and running target. Documentation is not qualification. Verify priority translation rather than copying Linux SCHED_FIFO numbers into Exec. Affinity is a restriction on eligible CPUs, not exclusive reservation.

## Candidate direction

Separate placement, parallelism, scheduling and admission. Sapience may express optional automatic/preferred/strict resource policies when the agentive environment starts; inference remains independently usable and owns execution admission and effective backend settings. Agents express workload needs, Flow coordinates dependencies, Passarela supplies model metadata, and Exec schedules tasks. No new library or scheduler is presumed. A strict request must report unsupported or failure rather than silently claim placement; preferred requests report actual placement and fallback. Avoid permanent core reservation, fixed thread counts, or assumptions about homogeneous cores. Model residence is independent of active compute use. Release owned workers and restore any modified caller settings at quiescence. Do not alter unrelated application tasks.

First explore a dedicated inference-owned task with inherited affinity and configurable backend thread count, keeping the existing serialization gate. Distinguish internal parallelism from simultaneous backend execution: affinity alone cannot bypass the gate. Consider polling controls, idle CPU, thread pool ownership, memory bandwidth, cache topology and oversubscription. Later concurrency requires an explicit audit of shared backend state, session/request lifetimes, cancellation, expunge, allocator and synchronization; Forbid/Disable alone must not be treated as inter-CPU exclusion. No blanket removal of the gate.

## Candidate qualification (not scheduled)

1. On the actual hosted image and a separate native pc-x86_64-smp VM, record image/SDK identity, compile-time SMP flags, active CPU count, effective task masks, pthread inheritance and observed CPU IDs. Test real simultaneous progress, not just thread creation. Use upstream SMP tests where available.
2. Compare 1/2/4/8 vCPUs and thread counts within available capacity, automatic versus explicit affinity, prefill versus decode, polling enabled versus disabled. Keep model, prompt, generated token count, context, SIMD and memory configuration controlled; repeat warm/cold trials. Verify output correctness and cancellation.
3. Measure TTFT, tokens/s, wall time, CPU time, idle consumption, memory, audio deadlines, lost KWS windows and barge-in latency. Report distributions and actual placement, not assumed linear scaling. Keep audio processing independent of blocking inference.
4. Only after SMP safety qualification, compare serialized versus concurrent independent backend workloads. Measure contention and responsiveness, not only throughput. Validate stop/drain and repeated lifecycle transitions.
5. AArch64 SMP and remote/accelerator targets are later candidates, not qualified by x86 results.

The current full-duplex voice increment remains independent of this research. No benchmarks were run for this note; current SDK affinity support, live CPU count, actual multicore performance and SMP safety remain unverified.
