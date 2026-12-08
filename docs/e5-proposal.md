# E5 implementation proposal

Status: approved by the maintainer. The implementation and hosted qualification candidate are ready for review. ISSUE-0021 tracks this delivery. [E5 evidence](e5-qualification.md)

## Objective and baseline

Consolidate the accepted inference interfaces and demonstrate their use by
real native consumers. Qualify a bounded cross-project workflow with
inference.library v4, agents.library v4 and the existing MCP checkpoint.
The E5 work belongs primarily in verification, reproducible staging and
consumer-facing contracts. Any core change must follow a reproduced gap.
Keep the experimental SDK and ABI. [Inference-first decision](adr/0001-inference-first.md) ·
[Architecture](architecture.md)

| Component | Baseline and evidence |
|---|---|
| Inference | `814229f620a86aa5896f48634f1cb46e061d0e5b`, experimental v4. E1 ncnn stateless CPU, E2 native C SNN temporal and adaptive, E3 async dispatch, E4 static llama.cpp CPU and bounded partials. [E4 acceptance](../AI_context/research/2026-12-08-e4-acceptance.md) |
| Agents | D4 implementation `4e9bdb9`, acceptance `296a99d`. D2 owns admission, authority, operation and quiescence. D3 consumes inference directly and preserves typed results/provenance. The opt-in D4 provider maps allowed actions to MCP and can serve inbound requests. The hosted D4 bench already ran the actual D3 adaptive result through D2 and MCP and verified D1–D3 with MCP absent. [D4 evidence](https://github.com/JJDSNT/aros-agents/blob/296a99d/docs/d4-qualification.md) |
| MCP | Implementation checkpoint `b8e30b7`; accepted D4 used its unchanged async and provider contracts. Keep transport expansion, OpenCode follow-up and ABI stabilization suspended. Verify only the relevant application-side calls. |

The inference header installed in the local accepted agents D3 build
(`.d3-work/final/inference-sdk/libraries/inference.h`) is byte-identical to
the inference baseline header. The staged production inference.library used
for the accepted agent fixtures has SHA-256
`a524c174bda33d61dd161ed7a6f42933dc0810c2d5a31bd6b6a656b6d6ce62ee`.
These checks establish local artifact correspondence. The native behavior
below is grounded in the accepted E1–E4 and D3/D4 runs. This investigation
performed no new native run.

## What the implementation already provides

- `src/inference.conf` keeps E1 vectors through the appended E4 generation
  vectors. `InfGetBackendInfo` enumerates the registered backend profiles.
  `InfLoadModel` and `InfLoadModelFile` keep buffer and file loading explicit.
  The E4 builder can omit llama.cpp and preserve E1–E3 behavior. Use backend
  capability discovery with the version guard for experimental consumers.
  [SDK and build](e4-experimental.md)
- `src/async/requests.c` bounds the queue and retained bytes, correlates
  requests by slot plus generation, excludes simultaneous work on a
  Session, and reclaims only after terminal, receipt, handle and partial
  obligations have cleared. `src/async/context.c` exposes those obligations
  through the existing request and signal vectors. E4 uses one outstanding
  partial and an independently reserved terminal receipt. Shared Exec wakes
  can represent several transitions. Preserve the E3 backend execution gate
  and per-session ordering for E5. [E3 contract](e3-experimental.md)
- In aros-agents `src/cognition.c`, D3 discovers capabilities, opens the
  inference library only for opt-in cognition, and associates one native
  Session with each cognitive binding. The consumer holds fragments, typed
  values and request receipts. Its current profile is one model per
  context and one active or retained result per binding. E5 does not need a
  hybrid model, new grouping abstraction or cross-session continuation.
  [D3 qualification](https://github.com/JJDSNT/aros-agents/blob/296a99d/docs/d3-acceptance.md)
- In agents `src/mcp.c`, D4 has independent authority and ownership of
  deferred packets and MCP loans. Its composed cancellation can leave a
  remote effect unknown, even when local inference completed. The
  inference execution flags describe model-side work only. Keep separate
  IDs and outcome oracles for the native inference Request, the D2
  operation and the MCP invocation. No component can infer authorization
  or remote effect from tokens, tensor values or a successful RPC alone.

## Proposed scope

Use the bounded hosted x86_64 reference agent as the primary integration
fixture. Pin the AROS image, SDK, compiler, source and binary digests,
fixtures and model provenance in one manifest. Prefer existing fixtures,
selectors, checkers and license records. The adaptive case provides the
lowest-cost whole chain, and the language case independently exercises
incremental receipts. Existing trained ncnn evidence remains the
traditional tensor control. The proposal creates no production dependency
from inference.library onto aros-agents or aros-mcp.

| Increment | Implementation and objective gate |
|---|---|
| E5a — Reproducible baseline | Rebuild or verify the pinned modular inference profiles and SDK. Run native clients against disk-loaded inference with both siblings absent. Verify ncnn logits against the stored oracle, adaptive SNN isolation and learning save/load/reset, and E4 tokens plus sampled logits against the pinned reference with its existing tolerances. Include a build without the language backend and check discovery/refusal. Stage known Exec fault-sensitive E1/E2 controls in separate boots. Record peak runtime memory where instrumentation exists, file size, observed stack or its measurement boundary, and configure-time dependencies. |
| E5b — Optional integration | Reproduce the accepted D4 adaptive vertical slice on the baseline and retain the D3 language receipt fixture against the same inference build. For one additional bounded scenario, keep an inference session or partial active while another owner operation waits on MCP. Show independent progress, refused authorization with zero dispatch, explicit capacity under a held receipt or packet, and no release before quiescence. Determine which phases commit effects from native receipts and endpoint counters. Keep language bytes/provenance, the application proposal and D2 policy separate. |
| E5c — Fix confirmed gaps and report | Compare candidate vs baseline for every reproduced failure. Record issue, owning project, minimal intervention and tests. Fix inference only for inference defects or proven missing contracts; put application mapping in the consumer. Run affected E1–E4 and D3/D4 controls after a fix. Publish artifact manifest, SDK compatibility and installation notes, ordered shutdown and failure recipes, and an evidence table by profile. Submit E5 for acceptance with the ABI still experimental. |

## Cross-layer acceptance

1. Inference alone starts, exercises E1–E4 and releases models, sessions,
   contexts and module references with both siblings absent. D3 works
   with MCP absent. Accepted D1/D2 behavior is outside inference execution
   and remains compatible.
2. The adaptive fixture records the typed D3 result, explicit application
   interpretation, D2 admission and MCP call/result. Denial attempts send
   zero invocations; accepted invocations match target counters. A language
   fixture proves partial sequence/ack behavior and terminal delivery at
   capacity, including a held receipt with independent progress. No claim of
   general model-driven tool reliability follows from either fixture.
3. Record pre-admission rejection, cancellation before first effect,
   cancellation after committed local work, and remote cancellation after
   send. Each layer yields one correlated local terminal decision. Preserve
   committed prefix or SNN update when evidenced, and remote unknown effect
   when the MCP contract cannot resolve it. Discharge each layer's ownership
   independently and show cleanup or documented retention under failure.
4. Record queue depth/bytes, loaded model and session footprints, signal
   or task costs, CPU time or throughput and elapsed/cancel latency by
   fixture. Report the measurement boundaries and baselines. Investigate
   regressions against the pinned artifacts before making performance
   claims. Record multiplatform or independent SDK evidence only when
   exercised.

## Choices and deferred items

A reference agent is the main gate because the accepted D4 fixture already
exercises the three libraries and has a bounded authority surface. ARDA
through MCP could provide a later consumer check if an explicit read-only
scenario and compatible deployment are ready. Pestinha remains valuable
for evaluating a real adaptive loop if its artifacts, runtime and scripted
reference are ready. Neither full port nor both examples are needed. A
shared owner loop can demonstrate independent progress without requiring
parallel backend kernels.

Retain the earlier combined-boot Exec `RemHead` fault as a separate
unresolved record. Use the documented isolated boot controls and stop on
crash or stall. Keep physical m68k, SMP, forced task-removal recovery,
independent SDK breadth and whole-path stack qualification visible.
They do not gate the proposed hosted profile. E6 modalities, E7 services
and new Compute or accelerator work keep their own review boundaries.
No API freeze or MCP transport work belongs to this proposal.
