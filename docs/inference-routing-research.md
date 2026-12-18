# Inference discovery, routing and scheduling — intermediate research checkpoint

Date: 2026-12-18. Status: **open research, not an accepted ADR or implementation authorization**. Owner requested an intermediate record of findings and remaining questions. Joint scope: Inference ISSUE-0012/0013, M3/M5/M6/M8/M10 and Passarela MM7/MM9/MM12. This checkpoint preserves the accepted ADR 0002, shared MODELS: namespace, Passarela Express II, Inference/Agents KITTY Express and Voice Express priorities. It does not freeze an ABI, start a port, add a release gate, change the conventional E7 acceptance, or require a new library, daemon or repository.

## 1. Why the previous server-centric proposal was insufficient

The standalone Inference Server (E7) is an optional HTTP protocol adapter and consumer of the native inference API. It is valuable for exposing an aggregated model list and compatible APIs, but cannot be the exclusive place for discovery, placement policy or scheduling: native applications, Agents and Flow must also be able to benefit without HTTP or a server. Separate:
- Model selection: choose a model for a task only when the consumer explicitly requests or permits selection.
- Provider/deployment routing: choose an eligible location of a selected model; do not equate opaque service IDs or different quantizations/revisions by name.
- Resource scheduling: admission, queues, fairness, priorities, concurrency, cancellation, accounting and placement among participating resources.
- Engine-internal scheduling: graph partitioning, kernels, device queues, tensor/expert placement, batching and cache internals remain backend responsibilities.
- Infrastructure management: deploy/start/stop/scale remote workers is a separate optional privileged control-plane concern, not a prerequisite for remote inference or a decided owner of production provisioning.

The intended scope includes ML and deep learning across language, speech, vision, embeddings, image/video, SNN and other supported typed workloads, not only LLM chat. No agent is required for deterministic inference routing. The Inference Server should reuse rather than duplicate the eventual native coordination; its public list is a policy-filtered projection, not a second authoritative catalog.

## 2. Current evidence (source inspection, not new native execution)

Reviewed Inference main commit [be5551f4](https://github.com/JJDSNT/aros-inference/commit/be5551f4b7a0585c073acbc04257c820768ef014) and Passarela main commit [1f8d6daa](https://github.com/JJDSNT/aros-modelhub/commit/1f8d6daac8f7998074b394917aff95c991db9860).

| Evidence | Established | Not established |
|---|---|---|
| [Passarela vectors 0.8](https://github.com/JJDSNT/aros-modelhub/blob/1f8d6daac8f7998074b394917aff95c991db9860/src/passarela.conf) and [public descriptors](https://github.com/JJDSNT/aros-modelhub/blob/1f8d6daac8f7998074b394917aff95c991db9860/include/libraries/passarela.h) | PasEnumerate/GetEntry, PasGetPlacements, PasResolve/ResolveAt, PasGetPackageInfo/GetFileInfo, PasGetLeaseStatus/Origin and PasReleaseLease support the existing local integration. PasAssess is an optional call into Inference (v7+ as documented by the header). | Remote endpoint descriptors, automatic candidate matching across local/remote, live readiness/quotas, filtered metadata queries and change generations are not demonstrated by these vectors. PasGetPlacements uses a bounded local placement array; do not silently truncate later remote candidates. |
| [Inference vectors v6.0](https://github.com/JJDSNT/aros-inference/blob/be5551f4b7a0585c073acbc04257c820768ef014/src/inference.conf) | InfLoadModelFile takes explicit backend, format and path. Model/Session/Context/Request handles and async submit/cancel/partial/ack are present. | No public resolver, provider enumeration or auto-routing API was demonstrated. InfQueryModelFileA is not in this main vector table; reuse the separately tracked E2 work rather than treating it as merged. |
| [Inference model/session implementation](https://github.com/JJDSNT/aros-inference/blob/be5551f4b7a0585c073acbc04257c820768ef014/src/inference.cpp#L291-L355), [backend lock](https://github.com/JJDSNT/aros-inference/blob/be5551f4b7a0585c073acbc04257c820768ef014/src/inference.cpp#L74-L92), [async worker](https://github.com/JJDSNT/aros-inference/blob/be5551f4b7a0585c073acbc04257c820768ef014/src/async/worker.c), [queue](https://github.com/JJDSNT/aros-inference/blob/be5551f4b7a0585c073acbc04257c820768ef014/src/async/requests.c) | Live model/session lists, task identity/ownership, model retain/release, bounded request queues and context workers are useful foundations. E3 accepted conservative backend serialization, not a permanent scheduling invariant. | No evidence of general cross-engine parallel scheduling, system-wide fairness, safe cross-task handle transfer or global GPU/cloud capacity guarantees. Shared state is not a scheduler by itself. |
| [Existing joint contract](inference-modelhub-contract.md), [ADR 0002](adr/0002-execution-infrastructure-and-modelhub.md), [Passarela review](passarela-integration-review.md) | Independent direct paths/bytes with MODELS:, catalog-mediated explicit handoff and leases, optional Passarela-to-Inference compatibility path, distinct metadata/estimate/admission/observation. | No accepted reverse dependency or autonomous resolver design. An internal Inference OpenLibrary of Passarela is contrary to the current ADR and would require explicit owner review before adoption. |

Existing Passarela E1/E2 and E4–E6 conventional qualification remain valid only in their documented scopes. Final E7 integration remains open in the reviewed README; ISSUE-0029 resident-library/CRT multi-consumer failure and E3 engine-backed GUI qualification remain relevant. Do not substitute a routing PoC for these gates.

## 3. The information boundary: two independent discovery flows

| Information | Authority / source | Lifetime |
|---|---|---|
| Package/revision, component roles/digests, alias, provenance, declared task/modality/format and artifact locations | Passarela or explicit caller reference | Catalog revision / immutable content |
| Remote offering, endpoint-scoped model/version and protocol/access-profile reference | Passarela or explicit configured endpoint; discovery via authorized provider adapter | Catalog/endpoint changes; not authorization |
| Runtime/device capability, supported shape/type/modality, profile and resource estimates | Inference/backend | Runtime/build/configuration-specific |
| Loaded model, session/cache affinity, in-flight requests, queue depth, memory, readiness | Inference/backend or remote provider observations | Volatile, time-stamped, unknown allowed |
| Price/quota/cold-start evidence | Provider adapter or configured limits | Volatile, unit/currency/time and scope explicit |
| Eligibility, execution policy, admission and effective placement | Inference, respecting caller authority | Revalidate before load/session/request boundary |
| Historical comparisons | Optional Passarela/application; Inference retains bounded in-memory observations | Evidence keyed by model, runtime/profile, target, configuration and method |

A model may be downloadable but not installed; installed but not loaded; registered but offline; advertised by a service but not ready or authorized. Keep logical model identity, immutable package, local placement, remote offering, deployment/replica, runtime and physical device separately scoped. A remote service may provide no digest, GPU identity, queue or pricing data. Never invent them. Do not store live counters, secrets or a duplicate authoritative model catalog in Inference. Remote catalog acquisition is distinct from remote workload submission and from provisioning.

## 4. Integration hypotheses: do not decide implementation yet

| Candidate | Benefit | Risks / required evidence |
|---|---|---|
| A. Existing caller resolves a single explicit candidate | Accepted baseline, simplest and independent | Caller owns placement selection; little autonomy for scheduler |
| B. Optional external composition adapter supplies a bounded candidate snapshot and coordinates acquire/release of the selected placement | Preserves ADR dependency direction, gives Inference ranking authority, avoids an extra query for each request | Snapshot staleness, authority transfer, retries on disappearing placements, lease ownership; external adapter must remain available through use |
| C. Registered optional resolver contract (callbacks or request/reply) enumerates and acquires on demand | Native Inference can request alternatives and re-resolve on invalidation; multiple catalog implementations | Callback/task affinity, reentrancy, registration/unregistration, module lifetime, cancellation, dead owner, context vs system scope, version negotiation |
| D. Inference opens Passarela directly on opt-in | Native simplicity, fewer adapter layers | Reverses explicit accepted ADR boundary, potential PasAssess recursion or mutual resident-library/CRT lifetime and lock issues; only reconsider with evidence and explicit approval |
| E. Optional service/message-port coordination | Potential system-wide visibility and asynchronous discovery, native clients need not use HTTP | Service lifecycle, IPC overhead, startup and shutdown, privilege/identity; do not mandate a resident process before B/C are evaluated |

Owner refinement (2026-12-18): compare B, C and D against A on equal footing; do not introduce an abstraction merely to avoid a justified feature-specific dependency. Study whether the existing caller-side pas_inf_load adapter can evolve into composition, or whether an explicitly activated native Passarela integration is simpler and safer. D still requires an ADR/contract review before implementation, not an obligation to rule it out. For C prefer an explicitly scoped handle, not implicit global registration of caller code. Never invoke external resolver code with scheduler/backend/catalog locks held or from a foreign worker/task without proven ABI and ownership. Keep application direct loads functioning without Passarela, network or SQLite. Passarela remains accessible without Inference. No new assign.

### Candidate semantic sequence (not API signatures)
1. Enumerate alternatives using a model/revision reference, or an explicitly automatic typed capability selector; bounded metadata only, no implicit download, execution, remote probe or lease of every candidate.
2. Assess eligibility (format, input/output schema, modality, trust, policy, backend/device limits and freshness), then rank eligible candidates. Unknown is not equivalent to available or cheap.
3. Select and acquire one exact placement. Resolve again if snapshot is stale; copy/retain metadata under an explicit lifetime contract. Local candidate identifies root, package and placement; acquire proper lease before accessing files. Remote candidate identifies endpoint, model/version and access scope; it does not require local files.
4. Revalidate/admit atomically for resources under Inference control. Estimates and probes are not reservations; remote admission is cooperative/opaque.
5. Execute through backend; hold lease/deployment reference for the full retained Model/Session/Request and deferred file-read lifetime, including out-of-core, partial streaming, cancellation and error recovery.
6. Quiesce then release; observe actual placement, selection reason, failures and measured costs. Re-resolve only when policy and session safety allow. No silent replay after effects or partial results, especially billable remote jobs.

Start with bounded lazy snapshots and explicit refresh/revision; later evaluate generation/TTL or native change notifications. Catalog and telemetry need independent freshness, offline behavior and limits. No database queries or provider network round trips per token, tensor or audio frame. Do not persist prompts, voice biometrics, tokens or credentials in routing history. Unknown/missing observations must degrade safely, not grant authorization.

## 5. Routing and scheduling policy candidates

Start with deterministic filter → score → select → acquire/admit, not a learned model. Hard constraints (model pin, modality/shape, trust/egress, budget ceiling, locality, deadlines when enforceable) must not be overridden by weighted preferences. Evaluate configurable ranking by load, readiness/model residency, latency including cold start and transfer, cost, power and cache/session affinity. Cost is not zero merely because it is unknown. Keep explicit model/target paths, local-only and user opt-in automatic model choice. No automatic modality or model substitution for an explicit pin. Stateful sessions remain bound unless a backend provides qualified state transfer; do not infer arbitrary cross-engine state compatibility. For automatic model selection first assess quality with task-specific tests; RouteLLM is relevant to language only. Later study adaptive policy with privacy-preserving metrics, deterministic overrides and explainable decisions.

Scope alternatives: per-request (stateless), per-session, per-context, shared library-wide admission among participating clients, and optional distributed coordination. Existing cooperative admission cannot promise global exclusion of external programs, drivers or remote clients. Avoid general OS scheduler, engine partitioner or generic production compute subsystem. On native AROS, inspect per-opener/task bases, callbacks and worker ownership before choosing lifetime/locking. Source uses Forbid/Permit in session pinning ([source](https://github.com/JJDSNT/aros-inference/blob/be5551f4b7a0585c073acbc04257c820768ef014/src/inference.cpp#L923-L933)); [AROS SMP guidance](https://developers.aros.org/fr/documentation/sys-dev/smp.html) states Forbid is core-local on SMP. Record a future concurrency audit including this site, not a reproduced bug or a requirement to deliver SMP before Express. Preserve LE/BE independence, fixed-width serialized fields and native calling conventions.

## 6. Additional research round: provider capability and protocol gaps

Do not equate an OpenAI-style model list with an operational scheduler interface. A provider may support one or more of discovery, introspection, execution, monitoring and lifecycle management independently. Record capability/version, authority and whether information is configured, observed, inferred or unknown.

| Reference | Useful signal | Limitation |
|---|---|---|
| [OpenAI model list](https://developers.openai.com/api/reference/resources/models/methods/list) | Available model IDs, basic metadata | No general per-deployment readiness, load, actual GPU or resource reservation contract |
| [Ollama API](https://github.com/ollama/ollama/blob/main/docs/api.md) | Installed/listed vs running models; useful reference for residency | Engine-specific data, not universal model identity or shared scheduling authority |
| [Open Inference Protocol V2](https://github.com/kserve/open-inference-protocol/blob/main/specification/protocol/inference_rest.md) | Model metadata and readiness, server liveness/readiness, typed inference across ML frameworks | Does not solve universal model discovery, quotas, cost, provisioning, or all generative streaming semantics; evaluate alongside existing E7 APIs, not an approved compatibility commitment |
| [RunPod endpoint types](https://github.com/runpod/docs/blob/main/serverless/endpoints/overview.mdx), [queue operations](https://github.com/runpod/runpod-plugins-official/blob/main/plugins/runpod/skills/runpod-usage/reference/networking.md) | Explicit queue submit/status/stream/cancel/health for supported queue endpoint; management/scaling separately | Handler schema and endpoint type vary; infrastructure control and billing authority are privileged and optional. Generic OpenAI facade cannot guarantee these operations. |
| [OpenTelemetry GenAI](https://opentelemetry.io/blog/2026/genai-observability/) and [metrics conventions](https://opentelemetry.io/docs/specs/semconv/general/metrics/) | Reference vocabulary for duration, token counts, queue/capacity and observability | Not a required port or universal quality/cost policy; modality-specific measurements required. Content capture remains off by default. |

Suggested benchmark vocabulary: queue wait, discovery/refresh latency, admission time, cold/warm load, inference/service latency, time to first partial/token/frame, throughput, memory and largest allocation, provider usage/cost where evidenced, cancellation time and actual quiescence. Compare local vs remote using transport overhead separately. Never promise latency budgets from static estimates.

## 7. Reference map (architecture study only)

- [Windows ML / ONNX Runtime](https://onnxruntime.ai/docs/get-started/with-windows.html), [OpenVINO AUTO](https://docs.openvino.ai/2026/openvino-workflow/running-inference/inference-devices-and-modes/auto-device-selection.html): native target selection, latency/throughput policies, explicit override.
- [MLflow Model Registry](https://mlflow.org/docs/latest/model-registry/), [KServe ModelMesh](https://github.com/kserve/modelmesh-serving/blob/main/docs/architecture/README.md), [Triton repository extension](https://docs.nvidia.com/deeplearning/triton-inference-server/archives/triton-inference-server-2410/user-guide/docs/protocol/extension_model_repository.html): identity/revision, acquisition vs loaded state, runtime placement.
- [gRPC custom name resolution](https://grpc.io/docs/guides/custom-name-resolution/), [Kubernetes list/watch](https://kubernetes.io/docs/reference/using-api/api-concepts/): extensible resolver and versioned snapshots/change notification; no need to port gRPC or Kubernetes.
- [OpenRouter routing](https://openrouter.ai/blog/auto-and-auto-code-routers/), [RouteLLM (ICLR 2025)](https://proceedings.iclr.cc/paper_files/paper/2025/hash/5503a7c69d48a2f86fc00b3dc09de686-Abstract-Conference.html), [LiteLLM strategies](https://docs.litellm.ai/docs/router/learn/strategies): model vs provider selection, cost/quality, load/latency policies.
- [Ray Serve multiplexing](https://docs.ray.io/en/latest/serve/model-multiplexing.html), [Triton batchers](https://docs.nvidia.com/deeplearning/triton-inference-server/user-guide/docs/user_guide/batcher.html), [Kubernetes scheduling framework](https://kubernetes.io/docs/concepts/scheduling-eviction/scheduling-framework/): model residence, pressure, filter/score, fairness and policy composition. Reuse native engines for internal batching/cache scheduling.
- [AROS ABI](https://developers.aros.org/de/documentation/specifications/abi/index.html), [native libraries](https://developers.aros.org/documentation/sys-dev/libraries.html): investigate per-task/opener base and hook calling convention. No assumption that host C callback behavior is qualified on m68k.

Sources are research references reviewed 2026-12-18; moving upstream docs must be pinned and licenses/dependencies reviewed before any implementation or port. No upstream code was imported.

## 8. What remains: research checklist and proposed evidence gates

These are research tasks, not new milestones. Existing roadmap acceptance and approvals prevail.

| Open question / experiment | Success evidence | Existing track |
|---|---|---|
| R1. Inventory actual candidate metadata, alias/revision/placement scope, remote reference and provider configuration; compare local and remote descriptor shapes | Metadata-only fixtures for conventional multi-root, managed compound and remote offerings (unknown version, same name/different identity, offline root); no forced local digest or path; no speculative schema freeze | Passarela MM7/MM9/MM12; Express E5/E7/E13 compatibility only |
| R2. Compare single selection baseline A with snapshot B and scoped resolver C; evaluate D/E only with evidence | Optional integration, absent library either direction, no callback under lock, no recursion, independent direct loading, worker/owner death, module reopen/expunge, ordered acquire and lease release. Reuse E7/E12 existing lifetime qualification, do not bypass ISSUE-0029 | M3/M6, MM12, ISSUE-0012/0013 |
| R3. Remote provider capability matrix | Document configured endpoint and authenticated probe, metadata vs live/ready vs actual submission, job IDs/stream/cancel, status uncertainty on disconnect, quota/price unknown, no local-only egress; OIP, Ollama, OpenAI-compatible, RunPod queue vs custom HTTP; mock is not live qualification | M0/M3/M5, MM9, ISSUE-0012 |
| R4. Scheduler policy and concurrency | Deterministic mock candidate filter/score; exact model pin, no eligible route, bounded queues, fairness under contention, resource revalidation, model residence, session affinity, saturated streams, cancellation and admission races. Test CPU/backend boundary before physical GPU/remote claims | M6/M8, ISSUE-0013 |
| R5. Measure incremental overhead | Matched native direct backend vs direct library vs scheduler with warm snapshot vs cold discovery/mutation vs optional HTTP; same model/profile/input/device, cold/warm and contention separately; timing distributions, CPU/memory/allocations, errors, unchanged correctness. Use backend integration guide; no invented overhead threshold/results | M8/M10/E7 |
| R6. Scope and lifetime | Verify shared admission vs per-context policy and cross-task ownership on qualified hosted x86_64, inspect SMP locking/ABI/endianness; m68k as supported, report blockers not cross-compile-as-runtime qualification. Evaluate daemon only if shared library coordination insufficient | M8/M10, existing SDK and endianness audit |
| R7. Infrastructure control | Compare endpoint execution-only, monitor-only and optional provision/scale capabilities; explicit authorization, cost ceiling, idempotency/reconciliation and uncertain effects; decide responsibility before any live provisioning. Do not conflate with Passarela artifact ownership | ISSUE-0012, M5/M8; deferred |
| R8. Interface review | Only after evidence, assess extensible native SDK and optional E7 projection consistent with ADR; reject mandatory catalog/network or new transport, preserve out-of-core and typed modalities; separate owner go/no-go before ABI changes | M10, E7a/b, MM12 |

Next research priority: R1–R3 desk review (including the FinOps and feature-scoped dependency refinement below) and bounded design fixtures first; R2 native lifetime evidence after existing blockers are resolved. No code/build/test, credentials, cloud resources, upstream changes or performance claims in this checkpoint. Keep direct loading and Express/J0/J1/Voice priorities intact. Update this record with evidence and explicitly distinguish hypotheses that are rejected, verified or still open; seek owner review before changing ADR 0002's direction.

## 9. Owner refinement — feature-scoped dependency and FinOps (2026-12-18)

The owner emphasized two points: cost is a central FinOps dimension, not merely incidental telemetry; and a necessary dependency should not be avoided for its own sake, but scoped to the functionality that needs it. Refine research criteria accordingly. This is a direction for evaluation, not a final decision that Inference must open Passarela, a change of approved Express scope or an ABI freeze.

### 9.1 Functional dependency rather than dependency avoidance

Basic execution (explicit local path/bytes, supported explicit endpoint) must remain independently usable. Catalog-mediated discovery, multi-location resolution and auto-routing may have logical prerequisites. If a direct native Passarela dependency for those features is the simplest justified implementation, it is a legitimate option, not an architecture failure. Compare it against external candidate-set handoff and registered resolvers using actual source/lifetime/overhead evidence. Avoid introducing glue libraries, service processes, registration frameworks or callbacks purely to satisfy a no-dependency preference.

| Feature | Candidate dependency boundary |
|---|---|
| Explicit local model execution | No Passarela required |
| Explicit configured remote endpoint | No Passarela required if the provider and authorized policy are supplied independently |
| Federated model queries and selection by Passarela alias | Passarela required for that catalog-backed feature (direct or mediated integration to be chosen) |
| Automatic routing across cataloged locations/services | Requires candidate discovery, provider evidence and policy. Passarela is the natural system catalog; explicit candidates can remain an alternate input if useful |
| Managed local artifact resolution | Proper Passarela lease/lifetime or equivalent accepted artifact mechanism; do not bypass its protection |
| Cost-aware routing | Requires trusted pricing/usage and authorized budget policy; not necessarily a Passarela dependency |
| Budget history/reconciliation | Requires a suitable persistence and accounting owner; the location is undecided |

Investigate optional OpenLibrary only when the feature is activated, supported version/capability negotiation, precise missing-library/unsupported-feature status, consumer/worker task affinity, reentrancy and unload ordering. A feature activation may fail without its dependency while independent operations still succeed. In the direct option, isolate metadata-only enumeration/acquisition from PasAssess (which calls Inference), release catalog/scheduler locks before cross-library calls, keep references until all leases/users quiesce, and test absence on either side plus multi-consumer/CRT/expunge hazards under ISSUE-0029. No automatic fallback to downloading or paid remote inference. Review ADR 0002 and synchronized contract explicitly if the direct option is selected; its existing rule remains the current implementation baseline meanwhile.

### 9.2 FinOps as an execution control loop

Cost-aware inference comprises planning, allocation, budget/admission, metering, reconciliation and optimization, not just recording a dollar value after a request. Model, provider, hardware and deployment selection can all change cost. Keep quality, privacy and latency requirements mandatory; a cheaper incompatible model is not eligible. Investigate cost per successful task/product outcome, not simply cost per token, and distinguish operational marginal cost used in scheduling from allocated total cost used for reporting.

| Stage | Required semantics / questions |
|---|---|
| Discover rates | Provider/account/region/SKU/model/revision/tier/currency, charge and usage units, price validity/source, negotiated rates and cache discounts; unknown or stale is explicit |
| Estimate | Expected and conservative upper-bound charge where supported; input/output/cache/reasoning tokens, request count, GPU seconds, warm/idle/cold-start, storage/egress, local energy or shared capacity as applicable |
| Authorize | Caller-defined local/remote policy, max per-request spending, scoped application/session/agent/workflow/user/account budgets, period and concurrency; no permission inferred from catalog presence |
| Reserve/admit | Atomic cooperative reservation against remaining scoped budget for concurrent requests where possible; reserve conservatively; strict policy rejects unknown/unbounded exposure unless explicitly allowed; separate estimate from provider-enforced limit |
| Meter | Capture actual model/provider, request/job ID, consumption categories, timing and observed provider charge; include retries, partial work, failures and possible ongoing charges after disconnect/cancel |
| Reconcile | Distinguish estimated, reserved, provider-reported, billed and effective/amortized cost; correlate later invoices/usage exports when available; release only safe unused reservations, retain unresolved exposure, deduplicate repeated reports |
| Optimize | Quality-constrained low-cost routing, cache affinity, batching within engine, warm versus cold/idle, local-vs-remote marginal cost; measure cost per successful workload, not only request count |
| Showback/budget | Expose authorized per-workload/model/provider/application/agent/workflow totals and budget remaining; optional rate/usage and reconciliation history; no hidden charges, no live cloud provisioning without separate authorization |

Use currency with fixed precision or checked decimal/scaled integer representation, explicit units and time windows; do not use binary floating-point as a ledger, conflate currencies or price credits as cash without an evidenced mapping. Keep quoted and actual costs separate. Pricing changes, shared workers, concurrent requests, failed cancellations, external account use and delayed invoices mean a local best-effort cap is not a contractual hard financial guarantee. If the provider can enforce a limit, distinguish its scope from cooperative limits. For strict ceilings, reject workloads without sufficiently bounded charges and report uncertainty. Avoid repeated financial network calls or durable writes per token/frame; account at meaningful bounded events.

Examples:
- API model billing may distinguish input, output and cached/reasoning units. Provider-reported usage can cover multiple upstream attempts or router-run tools; do not blindly multiply final token counts by list prices.
- RunPod Serverless billing is worker-time based (including time from start until fully stopped), not necessarily the inference duration. Warm idle capacity, failure and cold-start time may contribute. Allocate shared worker time explicitly; never claim a precise per-job invoice amount without evidence.
- Local inference is not free merely because there is no API tariff: distinguish incremental electricity/energy (if measurable) from allocated hardware, shared capacity and maintenance. For a routing decision compare compatible marginal costs; full FinOps reporting can include wider costs without inventing estimates.

### 9.3 Tentative authority boundary

Passarela remains the identity/catalog and endpoint-configuration authority; it may expose versioned reference price schedules and historical evidence if appropriate. Provider adapters remain the source of live tariff, usage and charge evidence where exposed. Inference needs real-time budget-aware admission, selection and attributable request-level usage events, regardless of native vs HTTP entry. Persisting a cost ledger, durable budget reservations across process/library restart, invoice reconciliation or UI is not decided by this checkpoint. Compare Passarela/application-owned history with a narrowly scoped accounting component/service only if needed. Preserve ADR 0002's bounded in-memory runtime statistics and no history writes in the hot path; durable cross-restart budget enforcement would require a deliberately reviewed authority, not an implicit side effect of opening a catalog. Agents and Flow may carry a scoped budget/attribution across a whole goal or workflow and aggregate costs without becoming model scheduling authorities. Inference Server is an additional authorized accounting/administration surface, not the sole source of accounting.

### 9.4 FinOps references and extension of research gates

- [FinOps for AI overview](https://www.finops.org/wg/finops-for-ai-overview/) and [Total Cost of AI](https://www.finops.org/wg/total-cost-of-ai-tca/): allocation, cost per useful outcome, lifecycle costs, forecasts, budgets and total vs incremental cost.
- [FOCUS 1.5 introduction](https://www.finops.org/insights/introducing-focus-1-5/), [FOCUS billed cost](https://focus.finops.org/docs/specification/v1-5/columns/invoice-detail/billed-cost/): billing/usage terminology, model billing/requester attribution, rate catalog preview, billed vs effective costs. Reference for future export/reconciliation, not mandatory standard/port or assumption that provider exports support it.
- [LiteLLM budget scopes](https://docs.litellm.ai/docs/proxy/users/), [Spend Tracking](https://docs.litellm.ai/docs/proxy/cost_tracking): attribution, rate maintenance, budget policy; compare feature availability and concurrency behavior, not mandated dependency.
- [OpenRouter usage](https://github.com/OpenRouterTeam/docs/blob/main/cookbook/administration/usage-accounting.mdx): reported charge/usage vs final model turn; distinguish estimates and provider accounting.
- [RunPod Serverless pricing](https://github.com/runpod/docs/blob/main/serverless/pricing.mdx) and [billing](https://github.com/runpod/docs/blob/main/accounts-billing/billing.mdx): time-based billing, worker type and start/stop cost; no assumed fixed price or live API requirement.

Extend R1/R3 with tariff/usage fixtures (token, GPU time, local, free tariff, missing price, price expires, multi-currency). Extend R4/R5 with budget-aware deterministic scoring and atomic cooperative reservation under concurrency, over-budget rejection, partial/failure/retry/cancel and stale-price tests, cost/reported charge reconciliation, matched overhead, no egress on rejected work; compare cost per useful task at matched quality/latency. Extend R6/R7 with unresolved charge after disconnect/restart, explicit budget authority and scope, unauthorized management negative tests. No new MM/M milestones, cloud spending or provisioned resources. FinOps is a first-class research criterion within M6/M8 and ISSUE-0012/0013; MM9/MM12 cover reference metadata integration; E7 may expose usage/administration only after native contracts are evidenced. Do not declare compliant FinOps/FOCUS reporting or strict financial guarantees based on mock tests.

## 10. Follow-up — budget authority, crash recovery and native integration (2026-12-18)

### 10.1 Evidence from deployed gateway patterns

- [OpenRouter credit and in-flight limits](https://github.com/OpenRouterTeam/docs/blob/main/api_reference/limits.mdx) separates account balance, API key cap and account-wide holds for running jobs, including long-running video. A hold is replaced by measured/reported cost at completion and retained through settlement. Not all fee categories are included in its estimate; this is a useful model, not a guarantee of strict ceilings.
- [LiteLLM budgets](https://docs.litellm.ai/docs/proxy/budgets) describes scoped budget checks, estimated reservations, unavailable-state fail-closed behavior, budget routing and different reset windows. Reservation scopes and support are not universal; its docs expressly distinguish reduced overshoot from a hard cap. [Fail-closed budgets](https://docs.litellm.ai/docs/proxy/fail_closed_budgets) illustrates pre-call estimation and substitution with actual cost, including limits for unpriceable routes.
- [Vercel AI Gateway budgets](https://vercel.com/docs/ai-gateway/observability-and-spend/budgets) uses overlapping team/project/key/user limits, all applicable checks must pass.
- [Google Cloud alerts-only budgets](https://docs.cloud.google.com/billing/docs/how-to/budgets) distinguish monitoring from spend enforcement. A warning does not reserve money or stop billing.
- [FinOps shared allocation](https://framework.finops.org/framework/capabilities/allocation/) distinguishes direct costs and policy-based shared costs (fixed, proportional, proxy metric). Keep raw metering separate from re-apportionment; version allocation policy and avoid double counting.

These reinforce a need to separate price catalogs, volatile capacity, financial commitments and reconciled history. Not a commitment to reproduce the gateways, their database deployment or Python stack.

### 10.2 Four concepts and their authority

| Concept | Authority and semantics |
|---|---|
| Budget policy | Authorized user/admin/caller context defines currency, scope, duration, ceilings, latency/quality/privacy constraints and allowed providers. Candidate native AI Preferences is the editor, not runtime enforcement authority; Agent/Flow can be delegated a narrower scope, not enlarge the parent. |
| Resource and cost estimate | Inference plus backend/provider rate evidence; expected and conservative bounded exposure separately; no charge committed by advisory assessment. |
| Budget reservation | A single consistent authority for each applicable scope across participating clients and outstanding reservations; formally distinct from the Passarela file lease. Inference's admission orchestrates the checks; persistence/physical packaging remains open. |
| Usage and settlement | Provider/backend and verified billing evidence, correlated to attempt and parent workload. Real-time observed/estimated and reconciled/billed cost separate, with currency, source, time and completeness. |

Two orthogonal leases: artifact lease prevents destructive storage changes while the model/retained session/deferred readers use it; resource reservation holds capacity under the scheduler's control; financial reservation holds budget for accepted potential spending. Their release criteria differ (file quiescence, resource quiescence, financial settlement). Cancellation acknowledgement is not proof of any of the three without the appropriate evidence. A local model may hold an artifact and memory but no external monetary reservation. A remote endpoint may need money without a local artifact lease. Never represent a financial reservation as an artifact lease or duplicate cost across ancestor totals.

### 10.3 Budget scopes, concurrent admission and uncertain execution

Define applicable scopes rather than imposing one universal hierarchy: system/account, provider credential or billing account, application, workflow run, agent goal, request, and optionally overlapping daily/monthly limits. If two scopes apply they are both checked; do not add their reported totals as independent spending. User/administrator authorizes a parent budget; a delegate may request at most the parent authority. Runtime identities must be validated, not treated as trusted from arbitrary HTTP headers or agent text. Carry opaque correlation IDs across components, not credentials or input content. Monetary unit and currency comparisons must be explicit.

Example (synthetic USD, not price data): $1.00 cap, $0.60 settled, two concurrent requests each with $0.30 conservative hold. A check of settled spend only would accept both; atomic check-and-hold admits one and denies or queues the other. Remaining local capacity becomes $0.10. If the admitted request costs $0.20, release its $0.30 hold and record $0.20 spend atomically; remaining $0.20. A new $0.30 hold still cannot fit. If completion/charge is unknown do not release simply due to disconnect or lease timeout.

Proposed semantics (not SDK names): calculate remaining = limit minus settled cost minus unresolved exposure minus active holds, with disjoint categories. Atomically reserve across applicable scopes, with all-or-nothing rollback on local failure. Recheck stale quote and policy on dispatch; strict mode rejects unpriceable/unbounded routes or unavailable budget authority. Soft notification, local bounded admission and provider-enforced caps are distinct modes; even a local conservative estimate is not a provider guarantee and extra/external charges may occur.

For paid execution define durable intent and local attempt ID prior to remote submission if recovery is required. The remote HTTP call cannot be committed atomically with a local database transaction. If a crash/timeout occurs after submission but before storing the provider job ID, mark outcome/financial exposure uncertain and reconcile by provider-supported correlation/idempotency if available; never assume such support or retry blindly. A request may have several distinct billable attempts under one logical parent; deduplicate repeated reports by scoped provider event/job/attempt identity, not by prompt or model name. Preserve history of adjustments/refunds and unsettled items crossing budget-period resets. No prompts, credentials, biometric content or full arbitrary provider responses in financial records.

### 10.4 Where should the state live?

| Candidate | Suitable for | Important limitation |
|---|---|---|
| Inference-owned bounded in-memory reservations | One native library instance and participating consumers, transient/per-run budgets, no persistent ledger in hot path | Cannot guarantee cumulative limits across expunge/reboot or other clients using the account. Verify that shared module state, worker ownership and SMP locks actually coordinate all participants. |
| Transactional persistent store (logical accounting module, not necessarily separate library/service) | Durable per-account/app/day/month reservations and reconciliation across restart | Requires one consistent financial authority, qualified storage and careful intent/effect recovery, bounded transactions; not a per-model catalog database. |
| Provider-issued capped credentials / budget service | Shared external accounts or multi-host delegation when provider enforces relevant caps | Provider-specific support/scope and exceptions; not universally strict, not a replacement for per-task local attribution and policy. |
| Parent-delegated finite envelope | Scoped Agents/Flow budgets or caller-authorized limited runs | Parent must reserve child envelope atomically, cannot mint independent authority. Recover outstanding reservations safely; never accidentally release the entire parent on child cancellation. |

The existing Passarela catalog is per physical MODELS: root (possibly offline/read-only). It is unsuitable as the *sole* scope or lifecycle of a cross-model financial ledger: changing a model volume or removing a package must not reset a monthly provider/user budget. Passarela can remain the preferred owner of provider/model reference metadata and catalog history; sharing its qualified SQLite infrastructure or even hosting an optional logically separate accounting facility may be evaluated, but do not conflate model ownership with financial account ownership. No new assign, storage location, service or module is selected here. Native AI Preferences (see [Sapience proposal](https://github.com/JJDSNT/aros-sapience/blob/main/docs/ai-preferences.md)) can edit declarative policy/rates/read-only views, not become mandatory for enforcement. Credential material must stay separately authorized, provider-scoped, never in model artifacts or accounting events; catalog references and user-approved access profiles are not authority by themselves.

[SQLite transaction semantics](https://www.sqlite.org/lang_transaction.html) allow one writer and explicit transactions; [atomic commit](https://www.sqlite.org/atomiccommit.html) depends on correct filesystem/VFS barriers. Current Passarela README documents qualified hosted AFS and limitations of hosted SYS:. Reuse existing native SQLite/VFS evidence as a starting point, not proof of a financial ledger's durability. Test record/replay and crash/reboot at each transition and do not mandate a persistent database for local-only or deliberately transient requests. No database writes per token/frame. No lock held across provider I/O. Do not introduce a new library or daemon to solve a hypothetical need.

### 10.5 Practical provider discovery and activation

One configuration flow: register an endpoint, protocol and model/offering identities in Passarela; use authorized discovery or manual entries where enumeration unavailable; configure trusted credential reference and pricing profile (not duplicate API keys); Inference obtains candidate references through explicit handoff or optional Passarela integration and invokes the appropriate runtime/provider adapter for volatile capability, health, use and execution. An explicit configured endpoint may bypass Passarela. The adapter is responsible for protocol-specific probes and job lifecycle; Passarela owns its persisted catalog references, not runtime queue state. One authoritative configured identity can be referenced by both, with explicit refresh and distinct readiness/capability/rate freshness. A provider may have no remote model listing at all; do not require it to qualify execution of a manually described endpoint.

For the direct dependency variant, prototype activation scoped to catalog functions or configured context, optional version negotiation, acquisition outside scheduler locks, lease pin through retention and cancellation, never call PasAssess from the Inference resolution path. Do not reopen the library on every request. Compare measured activation cost, handle lifetime/affinity and lock ordering against candidate set handoff and registered resolver; same direct-load regressions, absence tests, concurrent clients, unload/reopen, class of dependency failure. Reevaluate after ISSUE-0029; if simpler, request explicit ADR 0002 change without requiring an artificial intermediary.

### 10.6 Further evidence gates (refinements, not new milestones)

R1/R3: model/endpoint reference + capability + tariff/account scope fixtures including manual-only listing, remote unknown readiness, changing rates/currencies, unsupported charge categories; provider-reported spend vs estimate and aggregate invoice allocation.
R2/R6: compare explicit native direct activation vs snapshot vs registered resolver at same ABI baseline; no reverse invocation of assessment, no simultaneous cross-library locks, reference/lease and task ownership rules; artifact availability changes do not reset budgets.
R4/R7: simulate overlapping budgets and two concurrent paid calls (one rejected without egress), scope delegation, separate holds per attempt, cancellation/failure/uncertain charge, price expiry, cap reset with unsettled work, unsupported strict cap, replay/repeated reconciliation; verify no double charge or silent new spend on restart. Test persistence only with a qualified store and explicitly authorized experiment; keep provider caps and local cooperative authority distinct.
R5: benchmark discovery and warm routing/financial admission separately, including contention and optional durable write costs, no per-token disk/network overhead. Cost per accepted successful outcome at matched quality/latency, not cheapest tokens alone. Study cold-start vs resident shared capacity, idle-cost allocation separately from marginal route score.

Current conclusion: feature-scoped direct dependency is a serious candidate, not a new decision; durable budgeting needs a consistency domain that is not tied to a model volume, but may reuse existing infrastructure. No code, native tests, funds, provider resources or new product/repo authorized. Preserve Express and explicit direct execution. Next compare concrete provider metadata and bounded native activation/ledger state diagrams with synthetic fixtures.

## 11. Follow-up — cost/SLO-aware scheduling and model residency (2026-12-18)

### 11.1 Research findings: separate fast decisions from slow planning

[InferLine](https://arxiv.org/abs/1812.01776) combines a slower planner for hardware/replicas/batching with a faster adaptive response to load, targeting end-to-end latency constraints and cost across ML prediction pipelines. [Clockwork](https://arxiv.org/abs/2006.02464) studies predictable model execution and scheduling/lifecycle choices for DNN serving. [AlpaServe](https://www.usenix.org/conference/osdi23/presentation/li-zhouhan) studies bursty multi-model workload placement and device sharing, including the overhead trade-off of model parallelism. [Triton rate limiter](https://docs.nvidia.com/deeplearning/triton-inference-server/archives/triton-inference-server-2310/user-guide/docs/user_guide/rate_limiter.html) regulates execution across loaded models using resource demands and priorities. These support two distinct decision timescales, not a mandate to implement cluster scheduling or engine internals.

- Fast request path: bounded eligible candidate snapshot, model pin/quality/format/privacy/budget constraints, expected latency and uncertainty, current queue/memory/residency observations, ranking and atomic admission. No synchronous provider probes or catalog traversal per token/frame.
- Slower placement/lifecycle path: demand history, model residence, idle eviction, cache and working-set pressure, warm capacity, profiling and forecast. Any remote startup/shutdown, prewarming, provisioning or quota modification requires separate authority and cost admission. Do not promise arbitrary cross-task shared model handles or migration of stateful sessions. Respect current task ownership, session retention, leases and out-of-core deferred reads.

[Ollama keep_alive](https://github.com/ollama/ollama/blob/main/docs/faq.mdx) and [Ray Serve model multiplexing](https://docs.ray.io/en/latest/serve/model-multiplexing.html) are useful patterns for configurable residency and routing to already-loaded models. [RunPod worker lifecycle](https://github.com/runpod/docs/blob/main/serverless/workers/overview.mdx) includes billed cold start and idle timeout; [model caching](https://github.com/runpod/docs/blob/main/serverless/endpoints/model-caching.mdx) can change that exposure. A warm remote worker can be cheap for an additional request but expensive to retain. A warm local model may avoid load time but occupy memory needed by speech, vision or other consumers. Residency policy must consider both selection and future system impact, not simply LRU or cheapest instantaneous rate; make eviction cooperative, bounded, hysteretic and non-destructive to retained handles. No automatic global cache/sharing without native ownership evidence.

Candidate comparison:
- Predicted latency = queue + acquisition/load or cold start + transfer + execution + delivery (plus setup only when applicable). Separate TTFT/TPOT or first audio/frame and steady-stream deadlines from completion time.
- Expected marginal cost = estimated charge of the new work plus additional startup/idle/transfer/energy costs actually attributable to this decision. Track separate conservative exposure for budget admission; shared and amortized costs are reportable, not automatically marginal cost.
- Residency comparison (simplifying deterministic example only): a worker billed 0.001 USD/sec, expected idle gap 30 s and cold-start duration 8 s. Keeping warm costs 0.030 USD; stopping and restarting costs 0.008 USD for the cold start (ignoring shutdown/setup variation, baseline inference and other costs). If latency tolerance permits, stopping may be cheaper; for a 3 s gap keeping warm costs 0.003 USD. Actual next arrival and cold start are uncertain; incorporate SLO, risk and authorized provider controls, not a universal threshold. An always-billed committed worker has different marginal economics. No live worker was started or stopped.

### 11.2 Service objectives and useful throughput

[DistServe](https://www.usenix.org/conference/osdi24/presentation/zhong-yinmin) emphasizes throughput satisfying time-to-first-token and time-per-output-token objectives (goodput), not throughput regardless of service quality. [MLPerf Endpoints](https://docs.mlcommons.org/endpoints-submission-docs/understand/what-is-mlperf-endpoints/) measures an interactivity/throughput frontier across concurrency levels; [MLPerf Inference power](https://mlcommons.org/benchmarks/inference-datacenter/) measures whole-system power instead of treating TDP as actual energy. [vLLM production metrics](https://docs.vllm.ai/en/latest/usage/metrics/) expose running/waiting counts, cache use and phase latency; [InferencePool/Endpoint Picker reference](https://github.com/kubernetes-sigs/gateway-api-inference-extension/blob/main/site-src/api-types/inferencepool.md) uses queue/cache/model adapter signals for routing. These are references to shape observation, not required ports or claimed availability on AROS.

Consider a typed workload policy: interactive voice, real-time video, chat/streaming, batch image classification, embeddings, offline generation, or other backend-specific workload. Each defines meaningful output quality and latency criteria. E.g. voice first-audio and sustained rate, video frame deadlines/throughput, classification validated accuracy and response latency, LLM task quality and TTFT/TPOT. No one token-price/quality score is universal. For each model × backend × profile × target measure p50/p95/p99 as enough samples permit, throughput under concurrent load, success under objective, resident memory/load time, optional energy/price metadata. Report workload shape and confidence/unknowns; an observed p95 is not a hard real-time guarantee. Cost per successful result should include failed/retried billable work in the numerator and a quality/latency-qualified outcome count in the denominator. Avoid comparing different accuracy levels, input shapes or currencies as though equivalent. Model pin remains hard; quality model switching only with explicit authorization, including for cascades.

[FrugalGPT](https://arxiv.org/abs/2305.05176) studies language model cascades and [RouteLLM](https://proceedings.iclr.cc/paper_files/paper/2025/hash/5503a7c69d48a2f86fc00b3dc09de686-Abstract-Conference.html) studies learned model selection. Future policy may use such methods only with task-specific evaluation, known incremental costs, bounds on attempts and egress, session compatibility and authorization. Escalation after partial output or billable execution is not a transparent fallback. This is distinct from selecting a compatible provider for a model already chosen.

### 11.3 Deterministic first-pass algorithm — synthetic checked example

Proposal: filter hard requirements (authorized egress/endpoint, explicit model identity or permitted alternatives, required modality and quality, maximum cost, memory/capability, user deadline policy, session affinity); rank only eligible alternatives by the caller's explicit objectives. A simple candidate set and lexicographic sort is preferable to an opaque weighted sum at first. A score must never override a hard constraint; when all feasible alternatives fail, return a reason, allow bounded wait only under policy, or request a new policy. No silent escalation of cost or quality degradation. In production distinguish observed p95 target, hard deadline admission confidence and unknown measurement; fail safely under strict policy. A later Pareto frontier can present trade-offs between cost, latency, quality, throughput and energy without manufacturing an incomparable universal score.

Desk fixture evaluated in JavaScript during this checkpoint (five assertions passed, **not** implementation/native AROS/benchmark evidence). All numbers are invented to validate decision semantics, not measured costs, model accuracy or timings. Candidate identifiers and inputs:

| Candidate | Remote | p95 latency seconds | Illustrative USD micro-units | Synthetic quality |
|---|---|---:|---:|---:|
| local-cpu-cold | no | 24 | 1000 | 0.96 |
| local-gpu-warm | no | 3 | 7000 | 0.96 |
| remote-warm | yes | 2 | 15000 | 0.96 |
| remote-cheap-unknown | yes | 2 | unknown | 0.96 |
| local-cheap-low-quality | no | 1 | 500 | 0.75 |

Reference logic: filter by permitted locality, minimum synthetic quality 0.90, p95 goal and known cost within cap; sort ascending cost, then p95. Default goal 5 s, cap 10000 micro-USD, remote explicitly allowed. Change only the indicated parameter in each independent scenario. Cost fixture intentionally treats these as known bounded amounts; real estimates are not guarantees.

| Case | Expected / actual | Check |
|---|---|---|
| Baseline | local-gpu-warm | pass |
| Relax goal to 30 s | local-cpu-cold | pass |
| GPU queued (p95 = 8 s), default cap | no candidate | pass |
| GPU queued, explicitly raise cap to 20000 micro-USD | remote-warm | pass |
| GPU queued, raised cap but local-only | no candidate | pass |

Illustrative algorithm: `eligible = candidates.filter(locality permitted && quality meets floor && p95 meets goal && cost known && cost <= cap); sort by cost then p95; return first or none.` Actual prototype of this logic is not checked into native runtime and does not implement admission, reservation, estimate uncertainty, streaming, lifetime, SLA validation or provider execution. The next controlled native PoC should include concurrent check-and-reserve, stale state, caller-defined objectives, compatibility and quality evidence, and no paid call without authorization.

### 11.4 Integration and remaining work

Extend existing R4/R5: measure policy decision overhead distinct from provider discovery, load/cold-start cost and warm operation; compare direct local backend, current library and bounded scheduler; test no-candidate reasons, warm-residence bias under memory pressure, overloaded vs low-latency GPU, independent audio/interactive workloads, fairness/aging and budget rejection. R6: verify shared admission vs per-context/task model ownership and safe eviction/lifetime; no global reclaim of models with retained readers. R7: compare warm/idle pricing and authorized lifecycle changes without conflating inference with control-plane provisioning. R1/R3: resolver/provider descriptors must identify where a model is stored vs available vs loaded, live metrics freshness and modality-specific service objectives; Passarela knows catalog/reference identity, Inference owns observed execution state and policy. No additional compulsory dependency or ABI decision.

Keep the direct optional Passarela dependency candidate alive; compare only native feature activation alternatives that meet lifetime/scope and simplicity needs. Continue R1–R3 contract work before any scheduling implementation. No cloud resources, spend, hardware results or native tests in this round. Existing Express/Voice, ISSUE-0029, E7 conventional integration and accepted design review obligations remain unchanged. Sources accessed 2026-12-18; pin versions and licenses before reuse or port.


## 12. Passarela and FinOps — bidirectional economic catalog (2026-12-18)

See the [Passarela-centered research checkpoint](https://github.com/JJDSNT/aros-modelhub/blob/main/docs/research/finops-model-catalog.md) for the semantic record candidates, lifecycle feedback, prior art, sensitivity example and experiments. Passarela can catalog model identity, placements, execution offerings and provenance-bearing price references. The supplier remains the tariff/billing authority; Inference supplies runtime meters and owns admission/dispatch; the financial policy/reservation/accounting capability has unresolved physical ownership and persistence. Catalog prices do not authorize spending.

FinOps also feeds Passarela: observed demand, cost per comparable successful task, quality/SLO evidence and resource utilization can inform local acquisition, variant selection, placement and retention recommendations. A paid model acquisition can need budget authorization without involving Inference. No recommendation authorizes artifact removal or remote provisioning; retain ownership, leases and confirmation. Asset metadata and financial history have distinct lifetimes and sharing scopes. Direct local inference remains independent; evaluate feature-scoped optional catalog dependency under the owner refinement in section 9. Keep existing R1/R3/R4/R5/R7 and MM tracks, Express priorities and baseline contract. No native tests, ABI changes or newly accepted ADR.


## 13. Owner constraints: optional-open failure and no circular execution (2026-12-18)

The owner identified mutual library references and correct failure when
Passarela is absent as explicit design concerns. Direct optional
OpenLibrary remains the preferred candidate for study, not an accepted ADR
change. The [AROS developer documentation](https://developers.aros.org/fr/documentation/app-dev/introduction.html)
documents a NULL result on unsuccessful opening and a minimum version check;
NULL alone does not identify the particular cause. The current Passarela
vector table (blob 53a7c502dac3c9e8622a8a4eb4564e387d7b5a03) exposes
PasAssess; section 3 records its optional Inference consumer relationship.
This makes reentrancy a real design issue, not proof of a currently
reproduced deadlock.

Candidate invariants:
- No mutual startup or persistent open references. Inference core
  initialization/open succeeds without Passarela. Open only on explicit
  activation of catalog-dependent functionality, outside locks and in a
  context qualified for native library loading. No implicit autoinit/linker
  auto-open dependency. Do not open on every token, frame or request.
- On NULL, report a scoped dependency-unavailable status (name, required
  version, affected feature); do not claim absent vs old vs failed init
  without independent evidence. No crash, hang, unbounded retries, silent
  empty success or paid fallback. Direct local/explicit endpoint operations
  remain independently usable under their own authorization policy. A new
  explicit activation may retry; no permanent negative cache assumed.
- Metadata-only enumerate/resolve/acquire/release path must never invoke
  Inference or PasAssess, even indirectly. Passarela's explicit compatibility
  assessment may call a direct Inference file/component assessment path
  that never reenters the catalog. If necessary, pass already-resolved
  descriptors into that evaluator rather than call the general routing API.
- No cross-library call under catalog/scheduler locks, no ownership cycle
  via contexts/leases/callbacks, no library base used after close; hold
  all refs and leases until deferred reads and terminal quiescence, then
  release in defined order. Verify task affinity and open-count ownership,
  including the existing ISSUE-0029 multi-consumer/CRT concern. Split the
  API by semantics rather than invent a broker solely to avoid dependencies.
- Test both binaries independently, missing/old/failing library, retry
  after availability, concurrent activation, both call directions, injected
  recursion, cancellation/lease retention, closing one consumer while
  another runs, expunge and reopen, and no locks across calls. Qualify
  hosted x86-64 and m68k separately; preserve existing E7/E13/Express gates.
  A true dependency-cycle or failure/lifetime regression blocks adoption
  of this candidate. No new mandatory dependencies or vector names approved.

## 14. FinOps control and outcome economics — research deepening (2026-12-18)

The five research tracks from section 12 now have concrete hypotheses and
acceptance experiments. An independent aros-finops **research repository**
is recommended, not created here; physical library/service/persistence
design remains open. This note deliberately avoids moving economic authority
into the model catalog or the Inference scheduler by default.

1. **Outcome economics:** compare compatible alternatives by total chargeable
   attempts divided by accepted outcomes, with privacy, quality and latency
   floors and comparable task mix. Quality/outcome evidence is provided by
   the application, agent or workflow, not universally inferred by the
   backend. Keep failed and cancelled charges. Synthetic check: route A
   costs USD 0.010/attempt with 55% accepted; B USD 0.014 with 90% accepted.
   Expected cost per accepted outcome is 0.01818 vs 0.01556 respectively,
   under the illustrative assumption of comparable repeated independent
   attempts and fixed costs. B has lower cost per accepted outcome despite
   higher unit rate. Evaluate confidence, sample size and zero-success
   cases; no global quality score. RouteLLM demonstrates cost-quality
   threshold routing for LLMs, including a local/remote example, not proof
   of the same results for AROS or all modalities.
2. **Lifecycle and forecast:** use placement-specific storage, demand and
   cost data to recommend acquisition, retention, variants or retirement,
   with confidence interval/horizon and cold-start/lease/ownership constraints.
   Compare cost-to-keep versus reacquire; recommend, do not authorize.
   Forecast uncertain demand as scenarios; validate forecast errors
   retrospectively, no automatic hardware purchase, deletion or provisioning.
3. **Budget-aware admission:** separate atomic financial reservation from
   runtime admission. Proposed semantic ops quote/reserve/settle/reconcile
   (not ABI). Reserve across relevant parent and child scopes in one atomic
   operation; no double reservation for the same event. If an agent allocates
   child budget, count either reserved parent capacity or child obligations
   correctly, not both. On cancellation or local disconnect keep uncertain
   exposure pending until evidenced terminal billing or an explicit
   reconciliation policy. Strict paid policy rejects unknown/unbounded
   charges or unavailable authority; warn that cooperative ceilings cannot
   guarantee a supplier invoice cap. If actual exceeds reservation, record
   actual, expose overage and stop further admission as policy requires.
4. **Hybrid economics:** distinguish marginal execution cost for routing
   from fully allocated cost for financial reporting. CPU/GPU local cost
   may include measured energy and capacity; remote worker cost can
   include startup/idle/shared capacity and failed work; API rates may
   depend on tokens/cache/media/requests. A zero marginal rate is not free
   total cost. Do not convert unlike units into a token price without
   measured basis. Measure queue/SLO, concurrency, power, network, output
   and accepted task cost where available. Compare multiple cost pools and
   avoid counting shared accelerator or platform charges twice.
5. **Agents and Flow attribution:** propagate scoped workload/goal/run,
   workflow node, request and attempt identifiers plus source, model/offer
   and meter identities, billing account reference and price snapshot.
   Use trace correlation independent of the accounting event ID. Each
   independently charged operation has its own stable event ID; retransmit
   same event ID on retry of telemetry delivery, not when a new chargeable
   execution occurs. Parent rollups aggregate leaves without counting a
   parent summary again. Reserve across the entire goal, not each LLM
   invocation in isolation. MCP tools may have their own billable usage.
   OpenTelemetry GenAI conventions provide useful correlation/usage names
   (check maturity; provider name can identify instrumentation flavor, not
   billed supplier). No prompt, tool payload or credential in cost events
   by default. For durable accounting, separate evidence required for
   reconciliation from sampled observability.

### 14.1 Executed desk check and pending experiments

A small in-memory JS state-transition fixture (not committed runtime, no
threads, no persistence, not native AROS) passed 10/10 assertions. Using a
synthetic 1000 integer-microcurrency budget: reserve A=700, reject B=500,
retain A exposure after local cancellation, settle A=400, reject repeated
settlement, available=600, reserve B=500, settle B=650, expose remaining=-50
and block C=1. This intentionally demonstrates accounting for a provider
overrun rather than claiming a hard cap. The sequential fixture models
interleavings; it is NOT a concurrency/atomicity proof. A real test must
exercise two concurrent producers, restart/crash, unique scoped event IDs,
partial/late adjustments, mixed currencies, unavailable pricing, hierarchy
and failure before/after dispatch. Validate independent operation absent
Passarela and absent financial authority, and measure bounded overhead
separately for discovery, quote/reservation and metering. No actual provider
calls, native tests or charges.

### 14.2 Prior art and planning anchors

- [FinOps for AI overview](https://www.finops.org/wg/finops-for-ai-overview/),
  [Total Cost of AI](https://www.finops.org/wg/total-cost-of-ai-tca/),
  [Forecasting](https://www.finops.org/framework/capabilities/forecasting/),
  [Allocation](https://www.finops.org/framework/capabilities/allocation/)
  and [Workload Placement](https://www.finops.org/framework/capabilities/architecting-workload-placement/):
  outcome measurement, allocation, lifecycle and scenario planning.
- [RouteLLM](https://github.com/lm-sys/RouteLLM) and its
  [local model example](https://github.com/lm-sys/RouteLLM/blob/main/examples/routing_to_local_models.md):
  cost-quality tradeoffs, calibrated on representative work.
- [OpenMeter event practice](https://openmeter.io/docs/metering/guides/best-practices):
  deduplication by event source and ID, precision and dimensions. Metering
  architecture can be studied independently of subscription/invoice products.
- [OpenTelemetry GenAI attributes](https://opentelemetry.io/docs/specs/semconv/registry/attributes/gen-ai/):
  correlation, model and token meters, privacy and provider identification
  caveats. Consider mapping/export, not a mandatory runtime dependency.

Use R1/R3–R7 and MM4–MM12 as applicable; add experiments to future FinOps
research rather than introduce premature Express requirements. Preserve
accepted ADR 0002, E7, ISSUE-0029 and Voice priorities until reviewed.
Sources reviewed 2026-12-18. No new runtime dependency or ABI accepted.
