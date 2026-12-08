# E4 native runtime checkpoints

The standalone program ran on the pinned 256 MiB AROS hosted x86_64 guest
using GCC 10.5.0, llama.cpp b6500, bundled ggml CPU and the original E4
SmolLM2 Q4_K_M artifact. Apply [the local portability patch](../../../../tests/e4/aros-static.patch)
to the pinned runtime checkout for AROS only. The patch makes the bundled
dynamic loader unavailable on AROS and selects the ordinary file paths
when the SDK advertises POSIX macros without the mapping header.
No changes were made to upstream.

The first probe generated a matching 16-token prefix but did not complete
the two-context test. The targeted second run reduced the microbatch to
eight and added load memory sampling and runtime diagnostics. llama.cpp
raised the logical batch to 64. The second run successfully interleaved
two contexts sharing one model, matched all 16 tokens and 32 sampled logits
to the host with zero observed error, and completed cleanup. The 32-token
microbatch attempt remains incomplete. The precise reason its second
context did not finish is indeterminate.

| Observation on standalone AROS | Result |
|---|---:|
| Model file | 105,454,144 bytes |
| Standalone executable | 10,455,608 bytes |
| File load | 0.800 s |
| Drop in guest free memory across load | 125,819,728 bytes |
| Largest sampled drop during model loading | 129,629,520 bytes |
| First context incremental free-memory drop | 57,749,504 bytes |
| Second context incremental free-memory drop | 57,888,768 bytes |
| Free memory with both contexts | 15,663,776 bytes |
| First token after prompt submission | 1.245 s |
| Generation throughput excluding prefill | 4.22 token/s |

The sample tracks the system-wide free-memory count while the runtime
reports each load progress event. It gives a lower bound on peak
consumption. Context deltas include allocator and graph state.
The post-release free-memory count was 2,589,520 bytes below startup.
A single lifecycle does not establish the source of that residual.

Use [the standalone build instructions](../../../../tests/e4/README.md)
and compare `standalone.log` against the
[host fixture](../e4-host/host-trace.log).

## Disk-loaded module

The disposable `e4probe.library` generated the same 16 tokens and 32
logit samples with zero observed comparison error. The independent SDK
client verified deferred removal, first expunge, reopen and second
expunge using the variant with module-local C++ exit registrations.

The first unwrapped attempt completed real inference and first close.
The same client without a model ran through first expunge but did not
report a second open. The minimal pthread/stdio control passed both
opens. The wrapped variant passed both opens and drained 17 C++ exit
callbacks after the real model run, before unloading module code. Its
empty reopen found zero callbacks. The controls do not establish that
registration ownership caused the initial reload failure. Use a module
owned lifecycle for these callbacks in the production integration.

Build and run the module as described in the
[probe instructions](../../../../tests/e4/README.md#disk-module).
