# E4 acceptance on AROS hosted x86_64

The owner accepted E4. ISSUE-0020 is closed. The v4
implementation extends the existing disk-loaded inference.library with
a static llama.cpp b6500 and bundled ggml CPU backend, alongside ncnn and
native C SNN. No release was published.

## Acceptance evidence

| Criterion | Evidence |
|---|---|
| Artifact and reference | The pinned Apache-2.0 SmolLM2-135M-Instruct Q4_K_M file matched its published digest. The source is pinned independently of the converted artifact. Host logs record prompt IDs, 16 greedy tokens, their pieces, and 32 logit samples. |
| Hosted parity and module | The standalone and disk-probe runs matched all token IDs, pieces and sampled logits, with zero observed logit difference. Both executed two independently mutable contexts on one model. The disposable module validated removal, close, reopen and expunge with module-owned C++ exit registrations. |
| Integrated model and sessions | The v4 client rejected a malformed file. Two Sessions shared one retained Model, and a third Session returned busy. A prompt plus continuation too large for 256 positions returned invalid before decoding. |
| Incremental and backpressure | The v4 client matched all 16 expected token IDs and pieces. A second Session completed while the first held an unacknowledged partial slot. Terminal cancellation could be read independently with the partial still unacknowledged. Session and context release refused while the slot held a reference. |
| Cancellation and quiescence | Instrumented CPU callback tests requested cancellation within actual prefill and decode. Both returned llama decode abort code 2 before the terminal event. Prompt cancellation reported no output effects. Decode cancellation preserved the already committed prefix. |
| Abandonment and expunge | A client exited at a full partial slot with an accepted generation request, after closing its ordinary application open. The worker reclaimed its records and sessions and dropped the module hold. Deferred expunge completed. |
| Compatibility | The production v4 library passed the E1 lifecycle, E2 SNN coexistence and E3 async clients in separate boots. All three ncnn paths matched their 20 independent reference logits. The scheduler's partial-receipt retention check passed ASan and UBSan with the existing LeakSanitizer restriction. |

## Resource measurements

The pinned guest used 256 MiB RAM. The standalone run measured model load
at 0.800 s, first token at 1.245 s, and generation at 4.22 tokens/s excluding
prefill. The largest sampled load-time reduction in guest free memory was
129,629,520 bytes. The incremental session costs were 57,749,504 and
57,888,768 bytes. Both sessions left 15,663,776 bytes free in that run.
The sample is a lower bound on load peak, and system allocator effects
are included in the session deltas. These are measured standalone
runtime results. Library scheduling and partial receipts add latency of
their own. The final integrated native library file was 10,594,384 bytes.
See [raw runtime measurements](evidence/e4-aros/README.md) and the
[host reference](evidence/e4-host/README.md).

The integrated configuration caps prompt size, generated tokens,
context length, language models and sessions. Generation yields after
each prefill slice or token, keeps FIFO within a Session and reserves
terminal publication separately from typed partials. Canceled paused
requests are scheduled ahead of new admissions. E3 lifetime limits
continue to apply. Backend kernels are serialized.

## Portability and known limits

Local build adaptations select the static CPU registry and conventional
I/O. The first integrated build trapped in the Exec TLSF allocator while
using the parallel tensor-check path. The AROS CPU file port now validates
each tensor in its caller task. The focused retest passed. The precise
allocator failure mechanism remains undetermined. The separate historical
`Exec_43_RemHead` fault remains in its own record.

The experimental profile was qualified with one model and quantization
on the pinned hosted x86_64 SDK. It provides a fresh trajectory for each
request, greedy sampling and a 256-position context. Partial text is
length-delimited bytes, and a piece can split a UTF-8 character.
Multimodal payloads, hardware paths, permanent ABI, and broader model
compatibility remain future work.

[Experimental SDK and build](../../docs/e4-experimental.md) ·
[Clients and reproduction](../../tests/e4/README.md#integrated-library) ·
[Integrated raw logs](evidence/e4-integration/)

## Final targeted checks

The hosted v4 client rejected a synthetic GGUF v3 tensor descriptor using
retired Q4_2 with INF_MALFORMED and no Model. It then loaded the pinned
Q4_K_M model. An injected generation-request allocation failure returned
INF_NO_MEMORY, cleared the request ID and published no completion. The
Session could be released immediately. A new Session submitted successfully
on the same execution context and produced the expected first token.
This covers the admission allocation boundary and the retired encoding
fixture. [Log and reproduction](evidence/e4-integration/README.md)
