# ISSUE-0020 — E4 language models

Status: closed following owner acceptance and the targeted final checks.

Compare llama.cpp and standalone ggml using pinned sources, the E3 SDK and
small quantized GGUF candidates. Scope the first delivery to hosted CPU
inference and incremental generation with isolated session state. Study
tokenization, sampling, bounded partial results, cancellation and quiescence
while preserving modality-independent Request semantics. Submit the
implementation strategy for owner approval.

[Runtime audit and SDK probe](../research/2026-12-08-e4-runtime-audit.md) · [E4 proposal for approval](../../docs/e4-language-proposal.md)

The pinned SmolLM2-135M-Instruct Q4_K_M download matched the published SHA-256. The standalone probe and comparison scripts are versioned. The host build and native portability work are in progress.

The [host reference](../research/evidence/e4-host/README.md) passed the
first gate. Use the stored 16 tokens, byte pieces and 32 logits for the
standalone hosted comparison. Proceed with the static CPU cross-build.

The [AROS standalone and disk module gates](../research/evidence/e4-aros/README.md)
passed with the pinned model and local static-runtime adaptations. Library
integration and end-to-end incremental acceptance remain open.

Initial v4 integration on hosted x86_64 passed with serialized tensor
validation, two sessions shared one GGUF, and a saturated partial slot
did not prevent another session or the terminal event. The raw trap and
successful focused retest are in
[the integration evidence](../research/evidence/e4-integration/).

[Consolidated acceptance report](../research/2026-12-08-e4-acceptance.md). The targeted hosted check rejected a tensor using retired Q4_2 and passed generation-request allocation rollback and retry.
