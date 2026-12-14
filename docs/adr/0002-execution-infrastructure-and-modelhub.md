# ADR 0002 — Execution infrastructure, resource knowledge and ModelHub

Status: accepted as architectural direction by the owner, 2026-12-12.
It changes neither the current milestone nor the roadmap, and it
authorizes no new public interface.

## Direction

inference.library is execution infrastructure that should host the
widest practical range of models, backends, modalities and compute
resources. Qwen, llama.cpp and any other model or backend used so far
are instruments for developing and qualifying that infrastructure. They
are not the targets of its design.

- The library itself uses little memory and CPU.
- It uses the resources available, modest or large, and the native
  optimizations of each backend.
- It supports model architectures, sizes and formats as far as each
  backend can run them.
- It reuses contexts, sessions, buffers and caches.
- It adds heterogeneous and remote execution progressively.

Work on reduced resources finds and lowers the minimum requirements. It
does not set maximum limits. A limit in code must be either a technical
constraint of the backend or a resource check derived from the artifact
and the running system. Qualified scope is documented as evidence, not
enforced as a ceiling. Reduced-resource regressions stay in the check
set when capabilities grow.

## Relation to ModelHub

[AROS ModelHub](https://github.com/JJDSNT/aros-modelhub) owns what
exists and where: discovery, acquisition, verification, storage,
versions, aliases and configuration of local and remote models.
inference.library owns whether and how a model runs here and now:
parsing, compatibility, resource estimates, admission, placement,
execution, execution transport and data egress.

- Neither depends on the other for basic operation. The library takes a
  file path or an endpoint and never opens ModelHub. ModelHub reaches
  the library only through an optional adapter that opens it when it is
  present, ModelHub's MM7.
- ModelHub hands the library immutable artifact references. Resolving a
  model does not imply it can run.
- Estimates, statistics and evidence are keyed by an identity of what
  runs and how. A single local file has a content digest such as
  SHA-256, but that is one case. A remote model or inference service is
  identified by its endpoint and the model and version it reports, a
  multi-file artifact by its parts or its package manifest, and each
  identity is combined with the backend version, profile and
  configuration. An identity may be incomplete; results then carry less
  certainty rather than none.
- ModelHub may present the library's answers and keep their history.
  The library stays the source and the final authority. Admission at
  load time decides, because free memory and fragmentation change
  between a query and a load.

## Shared model namespace (accepted 2026-12-14)
MODELS: is the shared default assign, including multiassigns and explicit user paths. Passarela manages independent physical OCI Image Layout stores, ModelPack packages and complementary SQLite catalogs. Inference does not open those catalogs or require OCI, ModelPack or SQLite; applications may load native paths/bytes directly or obtain resolved paths/components and a lease from Passarela. Remote references do not require local weights. No PASSARELA: compatibility fallback is required. This does not change active Inference priorities or freeze an ABI.

## Resource knowledge

The library is the source of four categories of information, kept
distinct in any future interface:

| Category | Example | Depends on |
|---|---|---|
| Descriptive metadata | Architecture, tensor bytes, vocabulary, layers, KV heads, read from the artifact header | The artifact only |
| Resource estimate | Model, contiguous and session bytes that a backend and build profile need for a configuration | The artifact, backend version, profile and configuration; calibrated, not exact; no system state |
| Admission condition | Free memory, largest free block, live Models and Sessions, CPU features, and the verdict at the moment of a request | The running system now; changes between a query and a load |
| Observed statistic | Memory consumed, load time, first-token latency, tokens per second, KV prefix reused | One run on one system |

Qualification results, the checks that passed with an artifact, build,
guest and kernel, are recorded evidence kept in this repository and
outside the running library. ModelHub may hold them with the other
categories, but they are none of the four.

An estimate states what a configuration requires. Admission compares an
estimate with the resources available when the request arrives, and is
the only one that decides. The llama.cpp backend already separates the
two: `estimate` reads no system state and `admit` reads no artifact.

Resources are not only main AROS memory. Estimates and admission
conditions name the resource they concern, such as system memory, a
device's memory, a device queue, or a remote endpoint's quota and
latency, so future heterogeneous and remote backends fit the same
categories. A remote backend's local cost can be far below the model
size.

Estimates belong to each backend and profile. The llama.cpp findings
below must not be generalized to the library. A backend without a
reliable estimate reports unknown instead of guessing.

The library does not keep statistics history and does not write files
for statistics. Basic counters cost no allocation on the request path
and stay always on. Detailed tracing stays opt-in, as
`INFERENCE_TRACE_REQUESTS` and `INFERENCE_TEST_ALLOCATIONS` are now.
ModelHub or the application keeps history and comparisons.

## Interfaces kept possible

These are not implemented and not frozen:

- A feasibility query: given an artifact, a backend and a configuration
  such as context length, session count or profile, return the static
  metadata, the estimate and an advisory verdict against current
  resources, without loading the model. The llama.cpp backend
  separates its pure estimate from admission for this purpose.
- Backend capability discovery: formats, families, modalities, profiles
  and configuration ranges a loaded backend supports, extending the
  current capability bits.
- Execution statistics per Model, Session or request through size-tagged
  structures, so fields can be added without breaking callers.

- Configurable context length per Session, admitted against memory. The
  256 positions of the llama.cpp backend are the qualified scope, like
  the earlier parameter limit, not an architectural limit. The session
  estimate already scales with the context length; the KV cache, the
  reuse record and admission would follow a configured value.

Requirements and metrics carry their category, resource and units, and
allow unknown. ModelHub queries these interfaces instead of duplicating
backend knowledge.

## Baseline

[`AI_context/research/evidence/baselines/2026-12-12-hosted-x86_64.tsv`](../AI_context/research/evidence/baselines/2026-12-12-hosted-x86_64.tsv)
keeps the first measurements as a performance and resource baseline,
one row per value with its category, units, artifact, profile and source
log. Later changes compare against it, so a gain in capability that
costs efficiency is visible. Future statistics interfaces and ModelHub
can use the same categories and units.

## Foundations from the llama.cpp backend

Measured on hosted x86_64, 2026-12-12, and specific to that backend and
platform.
[Admission](../AI_context/research/2026-12-12-language-admission.md) ·
[Latency and KV reuse](../AI_context/research/2026-12-12-dialogue-latency.md)

- **Sizing.** Model memory is tensor bytes plus loader structures that
  grow with the vocabulary and the weights. Session memory is dominated
  by fixed graph metadata and vocabulary-sized buffers, not by the KV
  cache at 256 positions: 58 to 76 MB, of which 3 to 7 MB is KV.
  Allocations measured inside AROS differ from Linux RSS, which misses
  untouched pages. Calibrate on the target.
- **Fragmentation.** The total free memory is not enough. The scalar
  build needs one block for all weights, and Qwen 1.5B failed in a
  1,536 MiB guest whose largest block was 1,060 MB. Contiguity depends
  on how the backend groups buffers, which depends on the build.
- **Profiles.** The same artifact has different requirements and
  numerical trajectories per profile. AVX2 is 7 to 10 times faster here,
  needs smaller contiguous blocks and changes greedy outputs through
  rounding and the platform libm. Each profile is qualified on its own,
  with its own deterministic tokens.
- **KV reuse.** Reuse that keeps results exact depends on the backend's
  batch shapes. Here only whole prefill microbatches aligned to position
  0 are reused. Another backend may reuse more or nothing.
- **Quality and numerics.** With greedy decoding, any numeric difference
  can change a reply. One dialogue per configuration cannot separate
  model quality from rounding. Quality comparisons need a set of
  prompts, scored by the same criteria.
