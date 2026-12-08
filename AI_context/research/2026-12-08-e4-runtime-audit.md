# E4 runtime audit

## Audited candidates

| Candidate | What it supplies | Integration cost |
|---|---|---|
| [llama.cpp b6500](https://github.com/ggml-org/llama.cpp/releases/tag/b6500), `a7a98e0fffed794396b3fbad4dcdbbc184963645` | MIT C++ runtime with a C boundary. Model loading, vocabulary and tokenization, decoder architecture, session context and KV cache, logits, sampling, and bundled ggml. | Audit and adapt static CPU build, file I/O, POSIX assumptions, memory footprint and loaded-module C++ lifecycle. Reuse its implementation of language-specific behavior. |
| [Standalone ggml](https://github.com/ggml-org/ggml), `4b326040f9303c302abf1ab9703261be2286b167` | MIT tensor ops, quantized kernels, GGUF access, graph and device/buffer scheduling. The inspected simple example constructs its own graph. | Would require architecture-specific loading and graph construction, vocabulary/tokenizer, autoregressive loop, sampler and KV policy in the project. Use for a focused CPU kernel probe or future runtime reuse. |

Use the bundled ggml revision when evaluating llama.cpp. Source and headers
are commit-pinned. Common ancestry with other runtimes provides a review
opportunity for memory and device abstractions. It provides no binary
compatibility guarantee between snapshots. Keep symbols and runtime
structures private if a later backend uses its own ggml revision.

## Source findings and SDK results

- llama.cpp `CMakeLists.txt` separates runtime from common utilities, tools,
  examples, server, tests and CURL. Start with static CPU, disable these
  components, dynamic ggml backends, OpenMP, GPU features, host-native CPU
  tuning, llamafile and architectural extensions beyond the guest target.
  Use one compute thread and one batch thread. `ggml-cpu.c` still uses
  pthreads in its non-OpenMP path. Setting the thread count to one alone
  cannot eliminate compile or link dependencies.
- The bundled `ggml-backend-reg.cpp` includes `dlfcn.h` on the generic
  non-Windows branch and contains dynamic loader calls. Disabling backend
  plugins alone needs a source check and a minimal native build guard.
  Preserve static device registration. Prefer an AROS-specific compile
  guard rather than stubbing public POSIX behavior project-wide.
- `src/llama-mmap.cpp` chooses POSIX mapping and memory locking based on
  platform features. Set both options off and validate the fallback file
  path and memory at load. Avoid holding a second artifact-sized copy.
- The pinned SDK cross-compiled and linked small programs using
  `std::filesystem`, pthread create/join, 64-bit `fseeko/ftello`, and
  `posix_memalign` plus monotonic clock. The dynamic loader and mapping
  probes failed at include time. These were standalone link probes.
  Runtime, loaded-module availability and complete llama.cpp compilation
  remain unproven. Audit the POSIX CRT, C++ exceptions/unwinder, constructor
  setup, static objects, allocator cleanup and worker stack before a
  library integration. Reuse E1/E3 evidence as a starting point.

Run `sh tests/e4/sdk-probe.sh /path/x86_64-aros .e4-work/sdk` with the
[GCC 10.5.0 target used by E1–E3](../../docs/build-e1.md).
[Raw compiler output](evidence/e4-sdk/compile-link.log)

## Decoder behavior

The llama C boundary takes a Model and creates a mutable Context.
The pinned C header exposes `llama_vocab` through tokenization and
token-to-piece conversion, `llama_sampler_init_greedy` and
`llama_sampler_sample` for selection, and `llama_synchronize` for
the backend completion boundary. Logits and sampling belong to the
generation adapter. [Pinned C header](https://raw.githubusercontent.com/ggml-org/llama.cpp/a7a98e0fffed794396b3fbad4dcdbbc184963645/include/llama.h) Start with explicit
prompt bytes and greedy sampling. Add seed-controlled sampling only after
token IDs, EOS behavior and per-session RNG ownership are covered.
Byte pieces can split UTF-8 sequences, so use length-delimited payloads
and define whether the client assembles complete characters.

The CPU abort callback is a cooperative request during decode. In the
inspected `src/llama-context.cpp`, a failed or aborted microbatch
removes positions starting at that microbatch. Earlier successful
microbatches may have advanced the cache. Use bounded decode slices.
Report committed prefixes only when their position and state are
verified. On ambiguous partial state, require session reset or rebuild.
CPU backend return and required synchronization precede terminal
completion. Future offload must additionally prove fence completion and
buffer ownership across device execution.

## Model candidate and memory

The first candidate is [SmolLM2-135M-Instruct](https://huggingface.co/HuggingFaceTB/SmolLM2-135M-Instruct),
source revision `12fd25f77366fa6b3b4b768ec3050bf629380bac`.
The [QuantFactory GGUF mirror](https://huggingface.co/QuantFactory/SmolLM2-135M-Instruct-GGUF/tree/476854d00ede130660aba430d15f9347ad2e7d0e)
declares Apache-2.0 and lists the Q4_K_M artifact at 105,454,144 bytes
(100.57 MiB), LFS SHA-256
`8030f04528538d47bda434f6f0bdf3952c40a58123e4d5e755332f23731a8684`.
Verify the actual download and metadata before execution. Preserve runtime
MIT notices and model license/provenance separately. Do not commit weights.
GGUF is an artifact container with model metadata, tensors and vocabulary
information. Compatibility requires the architecture, tokenizer and all
used tensor encodings to match runtime support, beyond validating magic
and version. Start with one architecture and quantization.

The source config has 30 layers, hidden size 576, nine attention heads
and three KV heads. Assuming FP16 K and V with 64 elements per KV head,
the raw KV budget is 23,040 bytes per position, or 5.63 MiB at 256
positions and 11.25 MiB at 512, per session. These estimates exclude
allocator padding, extra cache organization, graph scratch, embeddings,
logits, runtime text data, stack and module footprint. Measure load peak,
steady shared Model, per-Session delta, per-request scratch, first-token
latency, throughput, and recovery after release. The 256 MiB guest budget
is a viability gate to measure. Start at a context of 256 positions and
cap request and session counts. Keep a tiny trained checkpoint candidate
for initial native diagnosis if the 135M model exceeds the budget.

No full runtime build, GGUF weight download, hosted generation, or
accelerator path was executed in this research checkpoint.
