# Dialogue latency and the revised Workbench sequence

## Finding

The controlled live dialogue measured 73.5 s and 88.6 s from the last
input audio to the first reply audio. Qwen generation took 56.0 s and
73.5 s of that. The earlier text check took 49.9 s for 14 tokens.
At this latency the assistant is not usable interactively, so latency
moves ahead of the GUI. [Live turn measurements](2026-12-11-dialogue-live-input.md#two-controlled-live-turns)

Two causes come from the source:

- `build_support/build-llama.sh` disables AVX, AVX2, F16C, FMA and
  SSE4.2. The Q4_K kernels therefore run their scalar paths.
- `inf_llama_slice` calls `llama_memory_clear` at the start of every
  request. The application sends the full ChatML history each turn,
  so every turn prefills the whole conversation again in 8-token
  microbatches.

## Host control

The pinned llama.cpp `a7a98e0` was built twice on the Linux host with
the backend's single thread and 8-token microbatch. The only difference
was the SIMD flags. The model is the locked Qwen2.5 0.5B Instruct Q4_K_M.

| Build | Prefill, tokens/s | Decode, tokens/s |
|---|---:|---:|
| Scalar, as in the AROS build | 2.34 | 2.05 |
| AVX2, FMA, F16C, SSE4.2 | 22.61 | 14.78 |

Larger microbatches changed AVX2 prefill only to 23.6 and 24.2 tokens/s.
At 2.34 tokens/s, prefill of a roughly 120-token history alone takes
about 50 s, which matches the native turn times. This is host evidence
only. [Raw output and build settings](evidence/dialogue-latency/host-llama-bench.txt)

## Platform status

AROS PR #2659 (hosted XSAVE task state) and PR #2620 (AHI ALSA capture
and duplex) were merged on 2026-12-12. The central reference image
`hosted-x86_64/2026-12-12-37ec9a91d0-image` contains both merge commits.
AVX state is therefore preserved across hosted task switches on the
reference image, which was the precondition for vector code in the
library. The voice checks still boot the older application-pair guest
with `AROS_TEST_KERNEL` and AHI overrides. Moving them to the reference
image needs its own SDK and image compatibility check.

## Native AVX2 increment

`INFERENCE_LLAMA_SIMD=avx2` builds the language and dialogue profiles
with AVX, AVX2, FMA, F16C and SSE4.2 and without compiler FP
contraction. The default remains the scalar build and adds no variant
to the cache keys; editing the build scripts still rebuilt it. The library rejects a host without these instructions
or without OS-enabled YMM state with `INF_UNSUPPORTED` at model load.
Builds are published as `language-avx2` and `dialogue-avx2`. The
checks select them with the same variable and boot the qualified
PR #2659 kernel through `AROS_TEST_KERNEL`, which now applies to every
check guest.

The pt-BR dialogue check ran back to back on the same host with the
768 MiB guest and the PR #2659 kernel:

| Build | Turn 1 | Turn 2 | Result |
|---|---:|---:|---|
| Scalar | 28.97 s, 14 tokens | 43.71 s, 13 tokens | Pass |
| AVX2 | 4.10 s, 14 tokens | 5.58 s, 13 tokens | Role adherence failed |

The AVX2 greeting was identical. Its second reply was "Olá, eu sou
Helena e moro em Recife.", a first-person echo of the user. It recalls
both facts but takes the user's role, so the check rejected it. The
scalar build answered "Seu nome é Helena e você mora em Recife." The
earlier model comparison already recorded such echoes for this model.
Startup took 3.28 s, and free memory after release matched the scalar run.

Numerics are deterministic but not bit-identical across compilers.
Three AROS boots of the standalone E4 probe produced identical tokens
and logits. Compared with the host AVX2 build (GCC 13.3), tokens agreed
for 12 of 16 steps with a maximum logit difference of 0.89, then diverged
at a near tie. The host AVX2 and scalar builds agreed on all 16 tokens,
with a maximum difference of 0.66. The scalar host and AROS builds
remain bit-identical. The E4 integration client therefore stops at its
scalar golden token check (line 117) with the AVX2 library. Disabling
FP contraction changed host logits from step 2 and AROS logits from
step 11. The compile
flags and defines of ggml-cpu are identical in both builds. No older
host GCC was available to isolate the compiler version.
[Dialogue logs](evidence/dialogue-latency/aros-qwen-ptbr-avx2.log) ·
[Scalar control](evidence/dialogue-latency/aros-qwen-ptbr-scalar.log) ·
[AROS probe boots](evidence/dialogue-latency/aros-e4probe-avx2-boot1.log) ·
[Host AVX2 steps](evidence/dialogue-latency/host-e4probe-avx2-steps.log) ·
[Host scalar steps](evidence/dialogue-latency/host-e4probe-scalar-steps.log) ·
[E4 integration](evidence/dialogue-latency/aros-e4integration-avx2.log)

Open decisions: the parity criterion for vector builds (tolerance and
variant-specific golden tokens instead of bit identity), and the model.
The speedup leaves room for a larger Qwen2.5 model, which needs the
library's 650M parameter limit raised and a larger guest. KV prefix
reuse is not implemented yet.

## Revised sequence

The owner delegated the sequencing on 2026-12-12. The assistant is one
of the sibling Sapience projects; the Workbench client is expected to
grow into KITTY in `aros-kitt`, which reuses this controller.

1. **Latency.** Qualify a hosted x86_64 llama.cpp build with AVX2, FMA
   and F16C on the reference image, with token parity against the scalar
   build and a CPU feature check that rejects unsupported hosts instead
   of trapping. Then reuse the session's KV cache for the common token
   prefix of consecutive requests, with exact-token regression against
   a cleared cache and correct state after cancellation.
2. **Controller.** Extract the dialogue core from the Shell client into
   an application-owned worker with a control port (start, stop, reset)
   and session-generation events. Qualify stop in every stage on that
   channel rather than on Ctrl-C alone. Synchronous STT and synthesis
   may finish a bounded step after stop; their results are discarded by
   generation. Sentence-level synthesis provides the cancellation points.
3. **Physical microphone smoke test** with per-stage latency, before the
   GUI. Full acoustic qualification stays in step 5.
4. **Zune client** on the controller: start action, listening and
   speaking states, transcript, text input. Build it as the seed of
   KITTY so the GUI is not written twice; KITT K1 and K2 can proceed in
   parallel because they do not depend on inference.
5. **Qualification** with a physical microphone and representative
   Portuguese interactions.

Wake word and barge-in stay later increments, as before.
