# ISSUE-0028 — Model query for Passarela Express E2

Status: in progress, 2026-12-13, on branch `e2-model-query`. Part of
Passarela Express (aros-passarela ISSUE-0001, delivery E2, decision D8,
approved by the owner). The owner decided that the Inference changes E2
needs belong to Passarela Express and do not wait for ISSUE-0026, which
stays this project's next increment. M6 experimental interface; it
implements the feasibility query that ADR 0002 keeps possible.

## Change

- `InfQueryModelFileA(backend, format, path, report, tags)`, library
  version 7 (`INF_MODEL_QUERY_VERSION`), appended to the vector table.
- `struct InfModelReport`, size-tagged, keeping ADR 0002's categories
  apart: support with the reason a load would give, descriptive metadata,
  the resource estimate for the backend and build profile, and the
  admission condition with an advisory verdict.
- llama.cpp: the same header read, family check and `estimate` as the
  load; no model is loaded. The family check is shared with the load.
- ORT: the file identifier and the existing file-size estimate; support
  unknown, because operator coverage is known only at session creation.
- No configuration tags yet (context length and session count are
  reserved). No persistence, no statistics.
- Documented in [E4 experimental SDK](../../docs/e4-experimental.md#model-query-library-version-7).

## Acceptance

From aros-passarela ISSUE-0001 E2:

- The query returns metadata and an estimate for SmolLM with no model
  allocation: with less free memory than the weights it still answers,
  with the same estimate and an "insufficient" verdict, and a load at
  that moment is refused.
- An unsupported architecture reports `unsupported` (generated GGUF of
  architecture `gpt2`).
- An unknown format reports `unsupported`; malformed files report
  `INF_MALFORMED` as the reason.
- The ORT estimate is reported (Piper Faber).
- With a model loaded the verdict is busy.
- Existing Inference regressions pass unchanged.

Check: `make check-hosted-x86_64-model-query` (dialogue profile).

## Progress

- 2026-12-13: implemented; check added.
