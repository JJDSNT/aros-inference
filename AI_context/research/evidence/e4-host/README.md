# E4 host reference

The test used the unmodified llama.cpp b6500 commit
`a7a98e0fffed794396b3fbad4dcdbbc184963645` and the approved
SmolLM2-135M-Instruct Q4_K_M. The 105,454,144-byte GGUF matched SHA-256
`8030f04528538d47bda434f6f0bdf3952c40a58123e4d5e755332f23731a8684`.
The upstream and converted artifact declare Apache-2.0; see
[license, revisions and provenance](../../2026-12-08-e4-runtime-audit.md#model-candidate-and-memory).
The model file remains outside the repository.

The probe loaded the GGUF by ordinary file I/O, tokenized the prompt into
five IDs, generated 16 greedy tokens and captured 32 sample logits. It
then replayed the same prompt with a second context interleaving a
different prompt. Both contexts shared the same model pointer. The
replayed token IDs and sampled logits matched exactly. This is a
same-runtime deterministic parity fixture.

| Host observation | Result |
|---|---:|
| Model load | 0.300 s |
| RSS high-water at model load return | 126,688 KiB |
| RSS after model load | 125,280 KiB |
| First context RSS delta | 7,464 KiB |
| RSS delta to second context snapshot | 9,356 KiB |
| First token after prompt submission | 1.004 s |
| Generation throughput including final decode, excluding prefill | 4.55 token/s |
| Combined RSS high-water | 142,948 KiB |

The second delta includes allocator/working-set changes accumulated
during the first generation. These are process snapshots from one run,
not allocator accounting or a guest performance estimate. The retained
RSS after freeing runtime objects does not establish a leak.

Use the [versioned probe commands](../../../../tests/e4/README.md) and
compare native results against `host-trace.log`. The log format records
decoded pieces as hex so that byte boundaries survive transport.
