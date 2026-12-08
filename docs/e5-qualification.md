# E5 native qualification and acceptance

The maintainer accepted E5 on 2026-12-08 within the functional scope
and hosted x86_64 profile documented here. The interfaces remain experimental.
No production source or ABI changes were required. The E5 fixture lives
in tests and depends on the pinned sibling test sources only to reuse
their typed policies and setup. The three production libraries remain
independent. [Native logs](../AI_context/research/evidence/e5-hosted/)

## E5a — Standalone controls

The disk-loaded E4 v4 baseline ran with agents.library and mcp.library
absent. The E1 comparator accepted all 20 ncnn reference logits
(maximum absolute error 4.17040863e-7). The isolated synthetic SNN
control completed both Session and model disposal, temporal execution,
reward, reset, learned state import and foreign-model refusal. The E4
headless integration passed exact expected tokens and byte pieces,
context limits, a retained partial with another Session making
progress, cancellation and release. Its logits are covered by the
pinned E4 acceptance reference, not newly sampled in this E5 run.
A separate v4 build without language passed backend enumeration and
GGUF refusal while loaded without either sibling.

Use blank scratch guests from the matched AROS image. Stage only the
libraries, clients and models for the selected profile. Run E1 using
`scripts/verify-e1.py` with the pinned E1 weights. Run the SNN client
without `--coexist` using `tests/e5/snn.script`. Run E4 through the
headless `tests/e3/run_hosted.py` with the pinned GGUF, the malformed
control fixture, `Stack 131072` and the existing `e4integration` client.
Use `tests/e5/no-language.script` with the no-language library and the
new `e5nolang` client.

The initial nested E2 run trapped in an archived ncnn client. A paired
control traced the trap to incompatible AROS startup offsets. Clients
built with the image SDK passed nested ncnn execution with live SNN
sessions. The second language Session in the 256 MiB Workbench guest
reached the existing free-memory guard. It passed in the 320 MiB
Workbench control and the qualified 256 MiB headless profile.
[Failure investigation and reproducible controls](e5-failure-investigation.md)

## E5b — Active cognitive and MCP work in one owner context

The new E5 overlap control opens one D2 owner context with an adaptive
D3 binding and a distinct D4 remote member. A denied attempt yields
no operation. An authorized MCP sleep is submitted to a real linked
server. While the same D2 context still reports the MCP operation
pending and nonquiescent, a real SNN request is submitted, pumped and
reaches committed native completion with three typed rates. Cognitive
and MCP operation IDs differ. Only after the cognitive receipt is
released does the owner request MCP cancellation. It observes
cancelled/nonquiescent before the provider return and cancelled with
unknown effect at quiescence. All adapter and agent-owned resources
then close. The separately collected server log proves one tool
execution and one cancellation, with no execution for the denied
attempt. This is additional overlap evidence beyond D3 or D4 alone.

Build the test with `sh tests/e5/build-clients.sh` and the matched
AROS_DEVELOPER directory, pinned aros-agents source and D4 build and
pinned aros-mcp source. Stage `e5overlap`, agents.library, inference.library,
mcp.library and the linked MCP server as `mcpserver-linked`, and stage the
synthetic LIF artifact as `d3.model`. Boot `tests/e5/overlap.script`
using the aros-mcp hosted runner. Run
`python3 tests/e5/verify-logs.py WORK/out`; guest boot success alone
does not prove the assertion or the server counters. Compare the
three rates with the pinned fixture oracle at absolute tolerance
1e-9. The delay gives the fixture an opportunity to send to the peer;
the endpoint count and post-send unknown effect are the independent
confirmation. This control does not measure production latency.

## E5c — Findings and review scope

Acceptance includes the composition evidence and the follow-up controls.
The example-client builder selects the matching startup objects, and
Workbench memory admission is documented with paired controls. Keep previously accepted E3
async lifecycle, D3 language receipt and D4 same-agent composition
evidence alongside the new overlap control. The new run demonstrates
separate cognitive and remote members of one owner context, not a
single deferred member with simultaneous modalities.

The MCP transport expansion, OpenCode follow-up and ABI work remain
suspended. SMP, physical m68k, independent SDKs, forced task death,
whole-path stack, and additional hardware/backends remain unqualified.
The native clients were qualified with the Developer SDK of the booted
image. Compatibility across independently built SDKs and AROS images
remains open. The startup control reproduced a concrete failure when
those layouts differed. The E1
headless run recorded host peak RSS 19,152 KiB and host wall time 7.22 s
including bootstrap. The SNN control recorded 25,600 ticks in 5,000 us
on the guest clock. Neither is a throughput, guest peak-memory
or end-to-end latency guarantee. File sizes and digests identify
artifacts, not live allocations. No new full-path stack or mixed-load
resource profile was measured.

## Pinned inputs

- AROS/SDK source `cf305037adbc34dbe47cc1777f2a560eda58232d`, GCC 10.5.0,
  hosted non-SMP x86_64. Inference source `814229f`, agents implementation
  `4e9bdb9` and acceptance `296a99d`, MCP implementation `b8e30b7`.
- inference.library E4 SHA-256
  `a524c174bda33d61dd161ed7a6f42933dc0810c2d5a31bd6b6a656b6d6ce62ee`.
  No-language control
  `4742b1dcd14940cc2230a6e50f265aeb87c469759e303a937df2b8eb498ed11d`.
- agents.library v4
  `554114248ce07078ca581da3b40a2a3e71a6180a15a75082c74a913edc3cc107`.
  mcp.library
  `7998738969b269c8656166ce488510efc441461e46fc34e252685263440d7d48`.
- SmolLM2-135M-Instruct Q4_K_M
  `8030f04528538d47bda434f6f0bdf3952c40a58123e4d5e755332f23731a8684`;
  synthetic LIF
  `82d4865553d400e32e4ad0411b322abf5d7360dc9a3642c98c819eef19c86d1f`.
  [E1 weights and licensing](build-e1.md) · [E2 fixture](build-e2.md) ·
  [E4 model/runtime licensing and provenance](../AI_context/research/2026-12-08-e4-runtime-audit.md)
