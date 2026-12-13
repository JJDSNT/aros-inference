# Language model admission and the Qwen2.5 1.5B comparison

## Owner direction

Reduced resources serve to find and lower the minimum the library needs,
not to cap what it can use. The 650M parameter limit marks the initially
qualified scope, not a permanent architectural restriction. The library
should use the resources available, from modest guests to larger ones,
and later heterogeneous and remote backends. Keep the reduced-resource
evidence and widen the validation matrix progressively. Keep the scalar
and AVX2 E4 qualification deterministic and the official AROS toolchain.

## Classification of the previous limits

| Limit | Kind | Finding |
|---|---|---|
| `llama` ≤ 140M, `qwen2` ≤ 650M counted parameters | Qualified scope | The values of the two tested artifacts. Checked after the full load, so they protected no memory. Removed. |
| Artifact ≤ 640 MiB | Qualified scope | Raised from 112 MiB with the Qwen 0.5B artifact. Removed. |
| File + 96 MiB free above 112 MiB, else 136 MiB | Resource protection | Fixed margins that ignored the vocabulary, KV cache and buffers. Replaced. |
| 64 MiB free per session | Resource protection | Below the measured 75.6 MB of a Qwen 1.5B session. Replaced. |
| GGUF v3 | Technical | The parser and loader contract. Kept. |
| `llama` and `qwen2` architectures | Qualified families | Other architectures need tokenizer, template and generation checks. Kept, now checked before loading. |
| One Model, two Sessions, 256 positions, microbatch 8 | Scope and resources | Unchanged here. The context length matters for KV prefix reuse. |

## Measurements

`tests/e4/memory-probe.c` uses the backend session parameters and reports
memory per stage. The AROS guest numbers are system free memory, which
counts allocations. Linux RSS counts only touched pages and missed about
50 MB of graph metadata per context, so the AROS values calibrate
admission.

| AVX2 build, 2 GiB guest | SmolLM2 135M | Qwen2.5 0.5B | Qwen2.5 1.5B |
|---|---:|---:|---:|
| Tensor bytes | 103.7 MB | 485.5 MB | 1,111.4 MB |
| Vocabulary | 49,152 | 151,936 | 151,936 |
| Model load, consumed | 125.7 MB | 551.3 MB | 1,200.5 MB |
| Session, consumed | 57.8 MB | 62.2 MB | 75.6 MB |
| KV cache, estimated from metadata and logged | 5.9 MB | 3.1 MB | 7.3 MB |
| Load time | 0.64 s | 2.01 s | 3.17 s |
| Prefill, 120 tokens | 62.2 tok/s | 22.2 tok/s | 12.1 tok/s |
| First token after 120 prompt tokens | 1.96 s | 5.47 s | 10.07 s |
| Decode | 41.6 tok/s | 14.2 tok/s | 6.7 tok/s |

The Qwen 0.5B values in the 768 MiB guest matched the 2 GiB guest within
1%. The host run of the same probe gave the buffer split and the KV size
that the metadata estimate reproduces exactly.
[AROS probes](evidence/language-admission/aros-avx2-memory-probe-q15.log) ·
[Host probe](evidence/language-admission/host-avx2-memory-probe.log)

## Admission

The backend reads the GGUF header with the gguf API before allocating
tensor data. The gguf getters abort on a type mismatch, so every stored
type is checked. `llama_model_n_head_kv` aborts on a vocabulary-only
model, so the vocabulary-only load is not used.

- Model: tensor bytes + 8 MiB + 384 bytes per vocabulary token + tensor
  bytes / 16. Predicted 137.4, 582.5 and 1,247.6 MB against the measured
  125.7, 551.3 and 1,200.5 MB.
- Session: FP16 KV cache for 256 positions + logits and compute buffers of
  4 bytes × vocabulary × (microbatch + 1) + 56 MiB + 16 KiB per embedding
  unit. Predicted 75.8, 82.0 and 96.7 MB against 57.8, 62.2 and 75.6 MB.
- Each admission also leaves 16 MiB free for the rest of the system.
- Contiguity: the scalar build places all weights in one CPU buffer and
  needs a block of the tensor total. The AVX2 build moves repackable
  weights to a second buffer whose size depends on tensor types, so only
  the largest tensor is a certain contiguous need. In a 1,250 MiB guest the
  largest free block was 770 MB, below the 1,111 MB of tensors, and the
  AVX2 load still succeeded.
- If llama.cpp fails to allocate after admission, a largest free block
  smaller than the tensor total reports `INF_NO_MEMORY`, otherwise
  `INF_MALFORMED`.

The coefficients bound three models on one platform. They are calibrated
estimates for admission, not capacity limits, and new families,
quantizations or context lengths need new measurements.

## Validation matrix

`make check-hosted-x86_64-language-admission` runs the cases through the
library vectors for the selected build. Every case first rejects a
retired Q4_2 descriptor with `INF_MALFORMED` and checks that memory
returns after release.

| Case | Guest | Scalar | AVX2 |
|---|---:|---|---|
| SmolLM2: model admitted, session refused | 192 MiB | Pass | Pass |
| Qwen 1.5B: model refused before loading | 768 MiB | Pass | Pass |
| Qwen 0.5B: memory split into 200 MiB holes, then released | 2 GiB | Refused before loading, then admitted | llama.cpp allocation failed and reported `INF_NO_MEMORY`, then admitted |
| Qwen 1.5B: model and session admitted | 2 GiB | Pass | Pass |
| Qwen 1.5B: model admitted, session refused | 1,250 MiB | Not applicable | Pass |
| Qwen 1.5B: single weight buffer refused | 1,536 MiB | Pass | Not applicable |

The scalar check ran on the unmodified reference guest. The AVX2 check
used the PR #2659 kernel. Both E4 integration checks still pass, and
Qwen 0.5B remains admitted in the 768 MiB guest with both builds.
[Admission logs](evidence/language-admission/)

## Dialogue comparison

The same pt-BR check and criteria ran for both models and builds:
greeting by name, recall of name and city in the second turn, a
second-person answer, history and reset.

| Model | Build | Guest | Turn 1 | Turn 2 | Result |
|---|---|---:|---:|---:|---|
| Qwen2.5 0.5B | Scalar | 768 MiB | 29.0 s | 43.3 s | Pass |
| Qwen2.5 0.5B | AVX2 | 768 MiB | 3.7 s | 5.6 s | Fails role: "Olá, eu sou Helena e moro em Recife." |
| Qwen2.5 1.5B | Scalar | 2 GiB | 84.3 s | 125.7 s | Pass; greeting "conhecê-lo" uses the masculine form |
| Qwen2.5 1.5B | AVX2 | 1,536 MiB | 7.3 s | 9.9 s | Pass |

Qwen 1.5B passed with both numeric trajectories, while the 0.5B result
depended on the build. One two-turn dialogue per configuration is a
narrow sample. It does not establish general conversational quality.
Qwen 1.5B consumed 1,277 MB at dialogue startup with AVX2. The scalar
1.5B run in 1,536 MiB was refused before loading because its single
weight buffer needed more than the 1,060 MB largest free block.
[Dialogue logs](evidence/language-admission/aros-dialogue-qwen15-ptbr-avx2.log)

## Qualified and supported

Supported: GGUF v3 artifacts of the `llama` and `qwen2` families that
pass admission on the running system. Qualified: the artifacts, builds
and guests listed in `docs/e4-experimental.md`, each with evidence.
The artifact is pinned in `tests/hosted-fixtures.tsv`: Qwen2.5 1.5B
Instruct Q4_K_M, revision `91cad511`, SHA-256 `6a1a2eb6…407e`,
Apache-2.0.

## Finding, 2026-12-13: allocations before the weight buffer

The first KITTY run (scalar build, Qwen2.5 0.5B, 1 GiB guest, reference pair `37ec9a91d0`) was admitted and then failed to load with `INF_NO_MEMORY`. Before loading, the largest free block was 507,585,104 bytes against 485,452,288 bytes of tensors that the scalar build needs in one piece. llama.cpp makes its other allocations first, about 22 MB here, and they came out of that same block. The Shell checks in the same guest start with 509.8 to 511.8 MB and load; KITTY's open window left about 2 MB less. The hosted bootstrap allocates guest RAM as two host blocks, one of 512 MiB at a low address (in a 2 GiB guest: `RAM memory block allocated: ... (1610612736 bytes)` and `... 0x41734000 - 0x61734000 (536870912 bytes)`), so in a 1 GiB guest the largest free block is about half of the memory.

The failure was controlled, as required: no partial state, the worker reported the status, KITTY showed it and released everything. But admission accepted a load that could not succeed. A margin for the allocations made before the weight buffer in the contiguous estimate would close the gap; it is not implemented yet. The interactive profile (AVX2, Qwen2.5 1.5B, 2 GiB guest) needs only the largest tensor contiguous and is unaffected.
