# E4 experimental SDK

E4 appends vectors to the v3 interface. The hosted x86_64 build can register
the static llama.cpp CPU backend alongside ncnn and the native SNN backend.
Backend indexes remain discovery indexes. A client should enumerate until
the first unsupported index.

The ncnn backend also accepts an explicitly selected
[experimental fixed FP32 graph format](fixed-graph-experimental.md).

## Open, load and submit

Use `OpenLibrary("inference.library", INF_E4_VERSION)` on an E4-enabled
build. Discover `INF_CAP_GENERATE` and load a bounded single-file GGUF v3
with `InfLoadModelFile`. The first accepted artifact is the pinned
SmolLM2-135M-Instruct Q4_K_M. The experimental larger model scope also
admits `qwen2` GGUF artifacts within 650 million counted parameters and
640 MiB on disk. For artifacts larger than 112 MiB the loader checks free
memory against the file size plus 96 MiB before loading. Loading performs serial tensor validation in
the CPU file path. The implementation allows one loaded language Model and
two Sessions, subject to free-memory checks. A Session holds a context of
256 positions and an FP16 KV cache, retaining the shared weights through
its Model. This is an experimental Llama profile validated on the pinned
artifact. The pt-BR dialogue check records the specific Qwen artifact
and guest memory scope. Other artifacts require qualification.
[Portuguese dialogue](../AI_context/research/2026-12-11-ptbr-dialogue-models.md)

Submit length-delimited prompt bytes with `InfSubmitGenerationA`, with
a prompt cap of 4096 bytes and 128 generated tokens. Tokenized prompt plus
the requested continuation must fit the Session context. A submitted
request that exceeds the token limit completes with `INF_INVALID`.
The request copies the prompt and starts a fresh session trajectory. It
uses one sequence and greedy sampling. It stops at the token cap or an
end-of-generation marker. There is no implicit continuation across
requests. Later requests on the same Session follow its FIFO.

Clients that open library version 6 can pass `InfGenerationOptions`
to the existing vector by passing its `base` member and setting
`base.size` to the size of the extended structure. The flag
`INF_GENERATION_PARSE_SPECIAL` lets the backend recognize special tokens
in a caller-formatted prompt. Unknown flags are rejected. The original
request layout continues to treat special marker spellings as ordinary
text. Applications own chat template selection, history serialization
and separation of user text from template delimiters.

Session opening checks for at least 64 MiB of available system memory
before allocating a language context. Insufficient memory at this check
returns `INF_NO_MEMORY`; the live-session count has a separate
`INF_BUSY` limit. In the tested hosted Workbench profile the second
session was refused at 256 MiB and succeeded at 320 MiB. Available
memory depends on the boot profile and other allocations.
[Workbench memory evidence](e5-failure-investigation.md#workbench-second-language-session)

## Drain, cancel and close

- Wait on the existing `InfCompletionSignal` when there is no ready event.
  Drain terminal records using `InfGetCompletion`, and inspect each active
  request for partials with `InfGetPartial`. A signal is a wake-up and can
  represent multiple transitions.
- A partial has a type, length, sequence and type-specific element ID.
  `INF_PARTIAL_UTF8_BYTES` carries a byte piece and a token ID. Pieces can
  split a UTF-8 character. One partial per request can be outstanding.
  Copying it does not acknowledge it. `InfAckPartial` confirms the read
  sequence and allows the producer to continue. A full slot suspends that
  request at a slice boundary and allows other ready sessions to run.
- The terminal event uses the independent E3 reservation. It can be
  retrieved while a partial is outstanding. A canceled request can
  report committed partial effects when a prefix was delivered. Its
  terminal result has no aggregate tensor. Query the last committed partial
  sequence with `InfGetLastSequence` while the request is retained. Retain the request's identity
  until its partial and terminal receipts have both been acknowledged,
  and release the request handle independently.
- Cancellation can reach the CPU abort callback during decode. Quiescence
  and synchronization precede terminal publication. Pending requests
  and partials still pin their Session. After a close request, drain and
  release retained records, then retry context close. Abandonment
  quiesces the worker and reclaims its records. Ordinary opens remain
  application-owned under the E3 rules.

The designed graph slices use a microbatch of eight and one ggml CPU
thread. Kernels remain protected by the existing backend execution gate.
This contract does not promise stable ABI or hardware offload.

## Build and verification

Use `make hosted-x86_64-language` through the
[project Makefile](build.md) and use the
[pinned model](../AI_context/research/2026-12-08-e4-runtime-audit.md) for
verification. The E4 native build uses the same module-local exception
unwinder and routes static C++ exit registrations to the module's
expunge hook. The core profile provides E1–E3 operation and reports the
language format as unsupported.

See [the acceptance report](../AI_context/research/2026-12-08-e4-acceptance.md)
and [native tests](../tests/e4/README.md#integrated-library).
