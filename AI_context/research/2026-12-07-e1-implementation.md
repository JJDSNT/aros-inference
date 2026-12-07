# ISSUE-0014 — E1 implementation and acceptance evidence

The owner approved E1 with experimental inference.library version 1.0 for hosted x86_64 AROS. It embeds ncnn 20250503 CPU FP32 with seven enabled layer types and exposes generated SDK vectors for backend discovery, model loading and release, tensor metadata, session creation and release, and synchronous execution. The independent C CLI uses OpenLibrary and the generated vector declarations. Scalar C remains the contingency.

## Implementation and tests

- The model contract accepts exactly the 23,988-byte little-endian FP32 payload for the embedded MNIST-12 topology. It snapshots the payload, validates block tags and every weight encoding and uses a length-bounded ncnn reader. The public entry checks backend, format, shape, layout, type, alignment, buffer size, overlap and input value range. Output is copied from staging only on success.
- A session retains its immutable model after release of the public model handle. Public handles are task-affine and backend calls are serialized. The synchronous request owns its temporary input and workspace. Two distinct DOS tasks each loaded a model and executed independently while holding the same native module open. The CLI rejected use of the other task's session, verified a second inference while expunge was pending, and reaped the worker with ChildWait and ChildFree. The final close expunged and a fresh open passed.
- Four same-model controls used two sessions, distinct inputs and an alternating run after releasing one session. Each returned the expected independent result and zero retained bytes after both sessions were released.
- The production build passed three complete cycles in one guest. Every one of the 20 logits in each cycle matched the preserved ONNX Runtime reference. The maximum absolute error was 4.17 × 10⁻⁷. The instrumented build passed the same logit check, four model rollback checks, one session rollback check and nine request allocator failures. Failure left the output untouched and a retry succeeded. The test includes a real C++ exception unwound inside the module. It simulates allocation failure at selected sites, with whole-system exhaustion and exhaustive internal ncnn fault injection outside this coverage. ncnn reports a generic error for some failures during internal model preparation.
- Malformed tests include truncated and oversized payloads, an invalid block tag and a nonfinite weight. Binding tests include invalid shape, wrong element type, short input, aliasing and an out-of-range pixel. The approved topology bounds work and allocations independently of caller data. General ONNX, ncnn graph or hostile pointer parsing is outside this format.

## Measurements on the tested guest

| Metric | Observed |
|---|---:|
| Disk library, unstripped | 1,446,056 bytes |
| Independent CLI, unstripped | 44,944 bytes |
| Reduced ncnn archive | 967,582 bytes |
| Converted weights | 23,988 bytes |
| 128 synchronous requests with inter-request memory sampling | 45.00–45.05 ms per production cycle, about 0.352 ms/request |
| Guest free-memory delta after opening the module, first production cycle | 1,124,384 bytes |
| Guest free-memory delta during instrumented load and execution, largest sampled | 1,332,400 bytes (1.27 MiB) relative to its baseline |
| Whole guest memory used at the instrumented low-water sample | 5,525,706 bytes (5.27 MiB) by Exec total-minus-free |
| Whole hosted process peak RSS | 8,192 KiB production, 8,104 KiB instrumented |

The guest memory figures include the OS and active tasks. The delta includes the module and workload, including the second task when active. It is sampled at preparation and allocator checkpoints, so it can miss shorter transients. Linux peak RSS includes the bootstrap and its OS overhead. Single model preparation timed as zero at the hosted timer granularity. This is a CPU hosted measurement with two synthetic fixtures and provides no physical hardware performance claim.

The empty module loader control initially retained 75,776 bytes per open/expunge cycle, whereas raw LoadSeg/UnLoadSeg returned to baseline. The library now frees libstdc++'s module-local emergency exception pool in its exit hook. The same control then returned zero retained bytes in three cycles. The production CLI's baseline free memory changed by 208 bytes between the last two runs after the initial warm-up. A separate DOS-only control with reaped child tasks observed 224 bytes per task, at the same scale as this whole-guest drift. The controls isolate the module and model/session ownership from memory retained by the broader DOS workload.

## Native C++ build findings

The SDK autoinit helper bundle and genmodule must match. Compile ncnn and the adapter without PIC/PIE and suppress assembler relocation relaxation for this ELF loader. The bundled GCC 10.5.0 unwinder aborted in the instrumented failure test because it did not initialize the DWARF register size table. Frame registration alone did not make it safe. The matching hosted AROS GCC source already contains the register-size fix. E1 builds that object locally and explicitly registers and deregisters the module's frame table. It catches exceptions within the module. No upstream AROS or installed SDK files were changed. See [build, packaging and license notes](../../docs/build-e1.md) and the [separate runtime audit](2026-12-07-aros-cxx-runtime.md).

The owner accepted E1 and ISSUE-0014 is closed. The API and ABI remain experimental. The prior m68k compile/endian evidence is retained and no m68k runtime validation was attempted in this session. Pestinha and adaptive neural execution are scoped under post-E1 [ISSUE-0015](../issues/ISSUE-0015.md), without changes to E1 vectors, Compute prerequisites or agent integration.

[Raw logs, fingerprints and controls](evidence/e1-implementation/README.md)
