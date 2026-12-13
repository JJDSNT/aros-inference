# E4 experimental SDK

E4 appends vectors to the v3 interface. The hosted x86_64 build can register
the static llama.cpp CPU backend alongside ncnn and the native SNN backend.
Backend indexes remain discovery indexes. A client should enumerate until
the first unsupported index.

The ncnn backend also accepts an explicitly selected
[experimental fixed FP32 graph format](fixed-graph-experimental.md).

## Open, load and submit

Use `OpenLibrary("inference.library", INF_E4_VERSION)` on an E4-enabled
build. Discover `INF_CAP_GENERATE` and load a single-file GGUF v3 with
`InfLoadModelFile`. The backend supports the `llama` and `qwen2`
families. Other architectures return `INF_UNSUPPORTED` before loading.

The llama.cpp backend derives its memory requirements from the
artifact's header before any tensor data is read. They are specific to
this backend and build profile. A model needs its tensor bytes plus loader
structures that grow with the vocabulary and the weights. A session
needs its FP16 KV cache, buffers that grow with the vocabulary, and
graph metadata. Each admission leaves 16 MiB free for the rest of the
system, and the largest free block must hold the weights that cannot be
split: all weights in the scalar build, the largest tensor in the AVX2
build. Insufficient memory returns `INF_NO_MEMORY` before allocation. A
llama.cpp allocation failure after admission also returns
`INF_NO_MEMORY` when the free blocks could not hold the weights. There
is no parameter or file-size limit. Loading performs serial tensor
validation in the CPU file path. The implementation allows one loaded
language Model and two Sessions. A Session holds a context of 512
positions (256 before 2026-12-13; an experimental setting under
qualification, not an architectural limit: context and generation limits
are meant to become configurable per model, application and available
resources, with admission estimating the KV cache from the requested size) and an FP16 KV cache, retaining the shared weights through its
Model. A request reuses the Session's KV entries for the common
prompt prefix of whole prefill microbatches and recomputes the rest, so
its tokens equal those of a fresh Session. [Admission design and evidence](../AI_context/research/2026-12-12-language-admission.md)

Qualified artifacts, builds and minimum tested guests on hosted x86_64:

| Artifact | Scalar | AVX2 | Evidence |
|---|---|---|---|
| SmolLM2-135M-Instruct Q4_K_M | E4 integration, 320 MiB | E4 integration, 320 MiB | Golden tokens from the AROS-libm host reference |
| Qwen2.5-0.5B-Instruct Q4_K_M | pt-BR dialogue, 768 MiB | Admission, 768 MiB; dialogue role check fails | [Dialogue models](../AI_context/research/2026-12-11-ptbr-dialogue-models.md) |
| Qwen2.5-1.5B-Instruct Q4_K_M | pt-BR dialogue, 2 GiB | pt-BR dialogue, 1,536 MiB | [Comparison](../AI_context/research/2026-12-12-language-admission.md#dialogue-comparison) |

Supported artifacts outside this table pass admission but need their
own qualification.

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

Session opening applies the session admission above. Insufficient
memory returns `INF_NO_MEMORY`; the live-session count has a separate
`INF_BUSY` limit. Available memory depends on the boot profile and other
allocations. The earlier Workbench profile refused a second SmolLM2
session at 256 MiB under the previous fixed 64 MiB check.
[Workbench memory evidence](e5-failure-investigation.md#workbench-second-language-session)

## Model query (library version 7)

`InfQueryModelFileA(backend, format, path, report, tags)` is the
feasibility query of [ADR 0002](adr/0002-execution-infrastructure-and-modelhub.md),
added for Passarela Express E2 ([ISSUE-0028](../AI_context/issues/ISSUE-0028.md)).
It never loads a model. Set `report->size` to `sizeof(struct InfModelReport)`
and pass no tags: configuration tags are reserved, and a tag returns
`INF_UNSUPPORTED`. It returns `INF_INVALID` for bad arguments or a file it
cannot read, otherwise `INF_OK` with a report that keeps the ADR's
categories apart, each marked valid by a flag:

- **Support**: `INF_SUPPORT_YES`, `INF_SUPPORT_NO` with `reason` set to the
  status a load would return (`INF_MALFORMED`, or `INF_UNSUPPORTED` for an
  unqualified architecture, a format no backend of this build loads from a
  file, or a missing CPU feature), or `INF_SUPPORT_UNKNOWN` when the backend
  can tell only by loading.
- **Descriptive metadata** (`INF_REPORT_METADATA`): from the artifact only.
- **Resource estimate** (`INF_REPORT_ESTIMATE`): system memory for the
  load, its contiguous part, and one session at `context_length`, for
  this backend and build profile (`INF_REPORT_PROFILE_AVX2`).
- **Admission condition** (`INF_REPORT_CONDITION`): free memory and the
  largest free block when the query ran, the reserve, and an advisory
  verdict: admit, insufficient, or busy when the backend already holds its
  one model. Admission at load time still decides.

The llama.cpp backend reads the GGUF header and reports metadata for any
architecture, support for `llama` and `qwen2`, and its admission estimate.
The ORT backend checks the ORT file identifier and reports its file-size
estimate, with support unknown: whether the reduced operator set covers
the graph is known only when the session is created. ncnn and SNN load
from memory and report no support for a file. Qualified with SmolLM2
(scalar) and Piper Faber in the dialogue profile:
`make check-hosted-x86_64-model-query`.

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
