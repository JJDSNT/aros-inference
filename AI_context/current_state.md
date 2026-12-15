# Current state — 2026-12-12

**2026-12-13: reference SDK pair changed.** `~/aros-sdk/hosted-x86_64/current` is now `2026-12-12-37ec9a91d0-image` (AROS `37ec9a91d0`, GCC 10.5.0, binutils 2.32), promoted after an integrated qualification in which this project's full matrix passed without overrides (evidence in the pair's `qualification/consumers.txt`). Its kernel carries the XSAVE fix of AROS PR #2659 and its image the ALSA driver of PR #2620 (the same `ahi.device` `325494f1…` and `alsa.audio` `d5dc2af8…` used before as overlays), so `AROS_TEST_KERNEL` and the AHI settings are now optional, for testing other builds only. Build caches are keyed on the pair and rebuild once. `build_support/driver.py` accepts the pair's single `crosstools/` prefix.

Language admission now derives memory requirements from the GGUF header
instead of the 650M parameter and 640 MiB scope limits, which the owner
classified as the initially qualified scope. Weights, KV cache, buffers
and contiguity are checked before loading, and llama.cpp allocation
failures return `INF_NO_MEMORY`. Six boundary cases pass for scalar and
AVX2, and both E4 integration checks still pass. Qwen2.5 1.5B passed the
pt-BR dialogue criteria with both builds, at 7.3 and 9.9 s per reply with
AVX2 in a 1,536 MiB guest; Qwen 0.5B fails the role check with AVX2.
KV prefix reuse now keeps aligned prefill microbatches and matches a
fresh Session token for token, also after cancellation, in both builds;
the second pt-BR reply takes 5.4 s instead of 9.9 s on Qwen 1.5B AVX2.
The application-owned voice worker now holds the model, history and
helpers behind a control port with session generations. Stops in all six
stages pass, synthesis taking longest at 5.75 s, and the reply after
the stops equals a restarted worker's. All six earlier dialogue checks
pass through it. A load and expunge of inference.library loses 1.4 to
5.4 MB per cycle on hosted AROS, depending on the profile and whether a
model was loaded; the cause is open. The PR #2620 driver binary from
earlier evidence is gone; the merged driver from the 37ec9a91d0 image
was used. Next: the physical microphone smoke test.
[Worker](research/2026-12-12-voice-worker.md)
ISSUE-0026 registers, for later evaluation, the evolution of the build
system toward granular cache invalidation: a change to an independent
component must not invalidate backends whose effective inputs are
unchanged. Diagnosed causes: orchestration files in every profile key,
and one ONNX Runtime tree alternating between operator profiles.
Alternatives: keys from declared inputs, and ORT trees per operator
profile (storage, reuse and build time to be evaluated). Scheduled as the
next aros-inference increment, after the conversational one closes.
[Build system evolution](issues/ISSUE-0026.md)
ADR 0002 records the owner's direction: execution infrastructure for any
model, backend and resource level; ModelHub as an optional sibling; and
descriptive metadata, resource estimates, admission conditions and observed statistics
kept distinct for a future feasibility query and statistics interface,
which is not implemented.
[Admission and comparison](research/2026-12-12-language-admission.md)

Generation latency now precedes the Workbench GUI. The live turns took
73 to 89 seconds, mostly Qwen prefill. The llama.cpp port is built
without SIMD and clears the KV cache on every request, so each turn
replays the whole history at about 2 tokens per second. A host control
with the pinned llama.cpp measured 22.6 prefill and 14.8 decode tokens
per second with AVX2, against 2.3 and 2.1 for the current scalar
flags. AROS PRs #2659 and #2620 are merged and the central reference
image contains both. An opt-in AVX2 build (`INFERENCE_LLAMA_SIMD=avx2`)
cut the native pt-BR replies from 29.0 and 43.7 s to 4.1 and 5.6 s.
Host differences came from glibc, not the build: a Linux reference
linked with the AROS msun `expf`, `sinf` and `cosf` matches AROS bit
for bit for scalar and AVX2, and both E4 integration checks pass. The
Qwen 0.5B second reply became a first-person echo under AVX2, so the
model choice awaits the owner. KV prefix reuse and the worker control port
follow. The Workbench client is planned as
the seed of KITTY in the sibling `aros-kitt` project.
[Findings and revised order](research/2026-12-12-dialogue-latency.md)

KITTY v0 (aros-kitt `k3-kitty`) runs in AROS as a Zune client of the
voice worker: `make check-hosted-x86_64-kitty` with `KITTY_BINARY`,
AVX2 and `qwen15-ptbr` passes a typed and a replayed spoken turn
(2026-12-13). The worker now sends `VOICE_HEARD` and a 20 ms playback
envelope (`VOICE_ENVELOPE`); KITTY converts UTF-8 to the system charset.
llama.cpp logs only errors unless `SetEnv InferenceLlamaLog debug`.
The scalar 0.5B profile in a 1 GiB guest is admitted but fails to load:
[admission margin finding](research/2026-12-12-language-admission.md).

The next Workbench assistant increment is a nonblocking start, stop
and reset channel. Native tests qualified generation cancellation
without a stale reply and AHI playback abort with cleanup. A stop
sent to the dialogue process during capture waited for the helper's
12-second deadline. Forward that stop to the capture process and
verify that it closes before the application reports the session
stopped. STT and synthesis stop behavior still needs qualification.
[Native stop controls](research/2026-12-11-dialogue-live-input.md#session-stop-toward-workbench)

The Shell demonstrator now qualifies a two-turn Portuguese dialogue
with Qwen2.5 0.5B Instruct Q4_K_M in a 768 MiB hosted guest. The
application owns the ChatML template and turn history. The final check
confirmed a greeting, context recall, reset and library expunge. The
initial SmolLM2 and prompt controls remain documented. Broader response
quality, co-resident memory and interactive voice latency remain
open. [Model comparison and native evidence](research/2026-12-11-ptbr-dialogue-models.md)

The demonstrator has a native UTF-8 to PCM path for Piper Faber pt-BR.
An isolated eSpeak NG process creates sentence bindings, and the existing
ORT backend renders them through the optional TTS profile. Joining this
path to live dialogue and AHI playback remains open. [Native Piper text evidence](research/2026-12-11-piper-native-text.md)

The combined Shell dialogue profile passed two generated Qwen replies
through native Piper and AHI on hosted x86_64, with monitor evidence
and orderly teardown. Qwen recall varied across runs.
[Spoken Shell dialogue evidence](research/2026-12-11-spoken-dialogue.md)

The controlled half-duplex Shell check completed two live AHI turns
with WebRTC endpointing, JVscribe and contextual Qwen replies rendered
by Piper. Independent monitor evidence and lifecycle checks passed.
Recognition errors, semantic recall, continuous interaction and a
physical microphone remain open. [Live dialogue evidence](research/2026-12-11-dialogue-live-input.md)

VO10 demonstrates concurrent AHI capture and Piper audio playback,
echo suppression and interruption of the active AHI write on the
controlled hosted Pulse monitor route. Echo-only caused no interruption
and JVscribe recognized the distinct near-end speech after barge-in.
Physical acoustic paths, interruption of an active synthesis request,
and conversational continuation after the interruption remain open.
[Duplex viability evidence](research/2026-12-11-vo10-barge-in.md)

VO9 qualifies a controlled native half-duplex turn on hosted x86_64.
Live AHI monitor input was closed before JVscribe recognition, Piper
Faber rendered the selected reply, and independent monitor data
confirmed native AHI playback. Silence replay produced no reply.
Microphone coverage, arbitrary responses, multi-turn rearming and
endpoint-driven admission remain open. [Half-duplex evidence](research/2026-12-11-half-duplex-ahi-voice.md)

The owner selected the wake-word-activated pt-BR Shell demonstrator
as the next integrator. The earlier milestones retain their open gates.
[Demonstrator acceptance](../docs/voice-roadmap.md#active-work)

VO7 qualifies the prephonemized neural replay of Piper Faber pt-BR through the optional `tts` profile of inference.library on hosted x86_64. Three phrases matched Linux sample counts at 22,050 Hz, with dynamic duration, exact native repeatability and safe short-buffer rejection. The native phonemizer increment is recorded above. Playback integration and the parallel conventional and speech.device tracks remain open. [Piper Faber evidence](research/2026-12-11-piper-faber-inference-library.md)

VO6 now has native Brazilian Portuguese PCM replay through inference.library on hosted x86_64. The optional STT profile uses the native frontend and the reduced ONNX Runtime CPU backend with automatic dispatch on the kernel from AROS PR #2659. Both locked samples matched Linux CTC decisions and transcripts. The independent INT64 file and buffer controls passed. Live STT, streaming and longer files remain open. [Integrated JVscribe evidence](research/2026-12-11-jvscribe-inference-library.md)

The owner accepted the standalone ONNX Runtime profile, the hosted x86_64 port regularization and the core and language builds. The unified Makefile now also covers standalone ONNX Runtime, WebRTC AEC3/VAD, both SpeexDSP variants and the JVscribe frontend. The six hosted smoke targets passed in a single cached run. The integrated language profile passed at 320 MiB. Its 256 MiB compatibility remains pending. Bench migrations and other architectures remain deferred. [Execution order](../docs/roadmap.md#next-delivery) · [Build and tests](../docs/build.md) · [Component evidence](research/evidence/unified-build/hosted-components.txt)

The ORT AROS environment uses the central application pair. The standalone native controls passed for file operations, aligned allocation, monotonic timing, thread join and destruction, exception handling and RAII. The rebuilt pair resolves the compatibility-object requirements from the earlier SDK experiment. [ORT platform work](research/2026-12-10-ort-aros-platform.md)

The owner made reproducibility a permanent requirement for external AROS ports. The ORT recipe, patches, input checksums and licensing are tracked in Git. [Port requirement](../docs/aros-port-reproducibility.md) · [ORT recipe](../ports/onnxruntime/README.md)

The reduced CPU-only ORT 1.20.1 port passed the dynamic INT64 control on Linux and hosted x86_64 AROS. Both buffer and file loading passed on AROS with the central SDK. Binary size and guest memory samples are recorded. [Native control and scope](research/2026-12-10-ort-aros-platform.md#native-cpu-control)

The Exec worker wakeup is complete. Residual backend contention is tracked separately. The prior JVscribe frontend and Linux graph evaluation established the named tensor binding controls used by the native replay. [JVscribe evidence](research/2026-12-09-jvscribe-native.md)

Exec signaling now wakes idle workers with a timer watchdog for owner abandonment. Hosted lifecycle and paced regression passed. [Dispatch evidence](research/2026-12-09-worker-dispatch.md)

Hosted contention controls separated idle polling, global backend serialization and generation slice size. No runtime change was selected. Other capabilities remain paused for this increment. [Comparative results](research/2026-12-09-inference-contention.md)

The AHI/VAD increment is complete in its qualified scope. Hosted live AHI now also drives both trained KWS models through inference.library. Other capabilities and contention work remain paused for this increment. [AHI KWS evidence](research/2026-12-09-kws-ahi.md)

The voice roadmap resumed for AHI and VAD only. The qualified driver from PR #2620 now feeds the existing WebRTC endpoint probe at 16 kHz. [AHI/VAD evidence](research/2026-12-09-ahi-vad.md)

The owner authorized the integrated voice roadmap under [ISSUE-0022](issues/ISSUE-0022.md), superseding the prior voice implementation hold. Other E6 modalities and MCP expansion remain paused. VO0 is active. First evidence covers two explicit Flite voices on the host, the bounded PCM/energy replay control on the host and hosted x86_64, and a native speech.device catalog query. Audible native synthesis remains open because hosted ALSA did not have a default card/PCM. See the [audit, evidence and open gates](research/2026-12-09-voice-vo0.md).

VO8 remains open. The AEC3 static client links and runs on hosted x86_64. Its native replay measured 128 samples of algorithmic delay and missed the synthetic gate at the zero and 150 ms first-tap settings. SpeexDSP retains both numeric builds; the extra 12,288 bytes were traced to the three DOS file buffers. AEC3, SNN and single-session language generation completed a triple coexistence probe with identical AEC3 PCM and an 84.995 ms maximum observed wall interval around one DSP call. Live duplex, full resource qualification and neural voice gate contention remain open. [Evidence](research/2026-12-09-voice-native-increment.md)

Piper Faber pt-BR synthesizes on the host. JVscribe returned CTC transcripts on its synthetic WAV outputs. Two trained TFLite KWS graphs ran in the same host bench and WebRTC GMM VAD passed host/guest parity. Native ncnn demonstrated shape-dependent output in a standalone pooling graph; the Piper graph and inference.library public contracts require separate work. Local inputs, builds and full diagnostics now live in the ignored `.voice-work/` directory.

The first neural KWS replay now runs from PCM through MFCC and disk-loaded inference.library on hosted x86_64. IFG1 selects bounded fixed FP32 graphs through the existing Model, Session and Request vectors. Two model identities and three interleaved sessions passed, with exact replay scores under SNN and language overlap. Timing exceeded the 120 ms diagnostic threshold in 45 of 660 loaded requests. Piper output binding, JVscribe batch lengths and a host file-to-file turn advanced independently. [Current evidence](research/2026-12-09-voice-fixed-graph.md)

Paced KWS replay on hosted x86_64 isolated ready-queue and backend-lock delays under SNN and language generation, with 18 of 100 windows missed and 14 recovered bursts. WebRTC VAD endpoint replay passed with a gap; the available AHI mode did not advertise recording. Trained Piper and JVscribe operators now have native typed probes. Full-model evaluation and live capture remain open. [Timing and operator evidence](research/2026-12-09-voice-latency.md)

WSLg capture, playback and duplex passed the Linux controls with a process-local ALSA PulseAudio default. The matched AROS ALSA AHI driver implements playback only. Live guest capture remains open and contention work is paused. [Audio route and driver audit](research/2026-12-09-voice-wslg-ahi.md)

Direct AHI playback reached the WSLg RDPSink monitor. Native VAD replay also completed on Linux duplex capture, including gap recovery. AHI capture and duplex now have a separate [investigation](issues/ISSUE-0023.md).

ISSUE-0023 now has experimental AROS bridge, capture and duplex commits on the fork. WSLg native callbacks, unit reads and basic duplex passed. Capability advertisement remains disabled pending extended qualification. Other workstreams are paused. [Implementation and evidence](research/2026-12-09-ahi-alsa-implementation.md)

ISSUE-0023 qualified hosted x86_64 AHI ALSA record and full duplex on WSLg, including unit I/O, pending write cancellation after loss, real playback XRUN recovery and playback regression. The capability report describes the driver mode, with route availability checked at start. The submission passed targeted regression against the new AHI device base and is open as [AROS PR #2620](https://github.com/aros-development-team/AROS/pull/2620). Other workstreams remain paused. [Final qualification](research/2026-12-09-ahi-alsa-final.md)

ISSUE-0014 is closed following owner approval. E1 is complete on hosted x86_64 AROS. [Implementation report](research/2026-12-07-e1-implementation.md) · [Build and verify](../docs/build-e1.md)

E1 uses the approved ncnn 20250503 reduced CPU FP32 backend and SDK version 1. The independent inferencetest CLI executes a converted trained MNIST-12 CNN through the disk-loaded inference.library. All 20 logits matched the independent reference in three production cycles and in the fault-instrumented run. Tests cover malformed artifacts and bindings, retained models, separate-task clients, shared-model session isolation, expunge and allocation recovery. The native build uses matching AROS lifecycle tooling and a module-local unwinder from the image's GCC source tree. Expunge releases the module's libstdc++ emergency exception pool.

The API/ABI remains experimental. Prior m68k compile and endian-path evidence is preserved, with runtime validation outside E1. Compute remains research. Agent integration stays optional.

Stateless, stateful and adaptive execution are part of the [architecture](../docs/architecture.md). E1 implements stateless inference. [ISSUE-0015](issues/ISSUE-0015.md) records Pestinha as a candidate for post-E1 SNN research, including sparse implementation, custom ncnn operators, temporal state, learning isolation, persistence, licensing and neuromorphic Compute references.

The [separate AROS C++ runtime audit](research/2026-12-07-aros-cxx-runtime.md) records upstream provenance and local adaptations. The [post-E1 priorities](../docs/post-e1-priorities.md) preserve the earlier sequencing proposal.

ISSUE-0015 is closed following approval of the [Pestinha reference and backend design](research/2026-12-07-pestinha-snn.md). The original and both forks have identical neural source and reference outputs for the tested schedule. E2 [ISSUE-0018](issues/ISSUE-0018.md) is closed. The private C engine passes autonomous replay on the host. The experimental interface proposal was approved and integrated. The separate [m68k probe](research/evidence/m68k-0015/README.md) passed disk loading and big-endian decoding for a disposable C library. ncnn logged no logits in the bounded emulator attempts. [ISSUE-0016](issues/ISSUE-0016.md) and [ISSUE-0017](issues/ISSUE-0017.md) record independent upstream contribution candidates pending authorization.

E2 v2 is integrated and validated on hosted x86_64. Independent clients exercised both backends, including the ncnn client running while SNN sessions remained live. E1 logits matched prior reference values. [ISSUE-0018](issues/ISSUE-0018.md) was approved and closed. The native SNN memory readings could not resolve suballocations. This limitation does not block E2 closure. See the [native acceptance report](research/2026-12-07-e2-native.md) and [persistent reproduction instructions](../docs/build-e2.md). Local build outputs and acquired artifacts belong in ignored `.e2-work/` and can be regenerated using pinned inputs and versioned scripts.

[E3 ISSUE-0019](issues/ISSUE-0019.md) is closed after owner approval. Hosted x86_64 validated shared Requests, bounded execution, Exec completion, cancellation of real ncnn and SNN work, quiescence and module lifetime. The owner accepted the documented limits on ordinary opens, forced task removal and serialized kernels. Parallel backend execution remains a future opportunity. [Acceptance report](research/2026-12-08-e3-acceptance.md)

The pre-E5 combined-boot `Exec_43_RemHead` fault was traced in E5 to the archived ncnn client startup layout. Clients linked against the image SDK passed nested coexistence. [Investigation and evidence](../docs/e5-failure-investigation.md)

[E4 ISSUE-0020](issues/ISSUE-0020.md) is closed after owner acceptance and the final targeted checks. aros-agents D4 is accepted and closed within its hosted x86_64 loopback scope
(`4e9bdb9`, acceptance record `296a99d`). The maintainer accepted E5
on 2026-12-08 in the documented hosted x86_64 profile and closed
[ISSUE-0021](issues/ISSUE-0021.md). Acceptance covers the native standalone
controls, active cognition/MCP overlap and both failure follow-ups.
The [qualification record](../docs/e5-qualification.md) retains the open
platform, SDK/image compatibility, resource and lifecycle limitations.

The next priority is architectural investigation of Pestinha in an
independent `aros-pestinha` repository before E6. Its native application
integration will inform future priorities in the three libraries.
E6 and the other pending stages retain their scope. MCP expansion remains
paused at the approved checkpoint. [Roadmap](../docs/roadmap.md)

Pestinha P3 ran the original topology on hosted x86_64 through the
existing v4 synchronous and asynchronous request APIs. Six batches
returned identical results in both modes and matched the seeded host
engine. Learned-only transfer and malformed-state rejection passed.
The separate exact E2 host tape was reproduced. The D3 width rejection
belongs to the agents adapter. [Native consumer evidence](https://github.com/JJDSNT/aros-pestinha/blob/01a7ed9/docs/evidence/p3-hosted/README.md)

The [E4 runtime audit](research/2026-12-08-e4-runtime-audit.md) recommends a pinned static llama.cpp CPU port first. The SDK link probes confirmed several dependencies and found two missing POSIX headers. No native runtime or model execution has been established. The owner approved the [E4 proposal](../docs/e4-language-proposal.md) and implementation of ISSUE-0020. Build and acquired artifacts belong in ignored `.e4-work/`.

E4 acquired the approved GGUF and verified its LFS digest. Its reproducible standalone probe records prompt token IDs, greedy continuation, logit samples, resource use and session isolation.

Owner-approved roadmap extension: optional E7 inference services and API interoperability, outside the current E4 implementation scope. A standalone server may follow E4 acceptance independently of E5/E6; native inference.library remains protocol-independent. See [E7 roadmap](../docs/roadmap.md#e7--inference-services-and-api-interoperability-optional). No E7 implementation or release is authorized by this documentation update.

The E4 host reference passed with the pinned llama.cpp and SmolLM2 GGUF.
Sixteen greedy tokens and 32 sampled logits are archived. Two contexts
shared one Model and replayed the first trajectory with exact in-run
parity while interleaving the second.
[Host evidence and metrics](research/evidence/e4-host/README.md)

The optional E7 roadmap now includes E7g (multimodal workflow execution) and E7h (bounded ComfyUI API/workflow interoperability). These are future research targets above inference.library, dependent on relevant E6 capabilities, with no implementation authorized. See [workflow architecture](../docs/architecture.md#optional-audiovisual-workflows-e7g-e7h). At that point E4 was the active priority.

Owner-approved architectural clarification: E7g incubates an independent workflow execution component usable by conventional applications and agents; E7h adapts ComfyUI to that component. Neural graphs remain backend-owned; agent planning and autonomy remain in aros-agents. No mandatory dependency on agents or MCP, no new repository/library decision, and no change to active E4 scope. See the responsibility boundary in [architecture](../docs/architecture.md#responsibility-boundary-inference-workflows-and-agents).

The E4 [standalone and disposable module probes](research/evidence/e4-aros/README.md)
passed on hosted x86_64 at 256 MiB with microbatches of eight. Both had
zero observed error on 32 sampled logits and matched all 16 tokens.
The disposable module passed expunge and reopen with module-local exit
callbacks. Next integrate the backend and bounded partial results into
inference.library, retaining the native memory budget.

The integrated E4 backend passed the first disk-loaded v4 client run.
The first attempt with llama.cpp's parallel tensor validation trapped in
Exec's TLSF allocator. The local static CPU port validates tensors
serially in the file-loading path, and the targeted retest passed.
The client verified two sessions, 16 expected pieces, progress for a
second session while the first had a full partial slot, cancellation and
terminal publication with the slot full, drain, join and expunge.

E4 SDK v4 is approved and complete. The final hosted check validated generation allocation rollback and rejection of retired Q4_2.
Hosted evidence covers real prefill/decode cancellation, a saturated
partial slot, abandonment, expunge, deterministic generation, context
and session limits and preserved E1–E3 results.
[Acceptance report](research/2026-12-08-e4-acceptance.md)

## Shared model storage alignment (2026-12-14)

Passarela Express II is led by Passarela. Conventional MODELS: paths remain directly loadable; optional managed stores are isolated (provisional Passarela/ child per physical root). Any native discovery must exclude managed internal blobs; applications may optionally aggregate catalog results. No mandatory reverse dependency or OCI/SQLite/ModelPack parsing in Inference. Qualify integration with Passarela E5/E9 as needed without changing active priorities or ISSUE-0029 obligations. Documentation only.

## Passarela coordinated interventions (2026-12-14)

[Preliminary source review](../docs/passarela-integration-review.md) records E5/E7 conventional alignment, E9–E11 compound assessment, E12 lease coordination and E13 hybrid qualification. No implementation or test claims; preserve current priorities.

## Passarela Express II E5 source checkpoint

The [shared integration contract](../docs/inference-modelhub-contract.md) specifies direct native paths, root-scoped catalog resolution, complete component placements and lease lifetime across retained sessions and asynchronous work. At `b381995`, `InfLoadModelFile` dispatches the supplied path without catalog lookup, and the public vectors do not include `InfQueryModelFileA`. The Passarela checkpoint verified this source boundary. Current backend behavior for explicit `MODELS:` multiassign paths still needs runtime qualification. E7 will reuse the model-query work and qualify explicit and resolved loads, shared lifetime semantics and independent loading without Passarela.

## Express II E7 recovery checkpoint

This branch restores the prior integration work from the interrupted session.
It reuses the model-query implementation from `ee80285` and the CRT owner
prepared for ISSUE-0029. The standalone conventional path client exercises
the native `MODELS:` multiassign without Passarela linked or installed. The
dialogue library linked on the hosted bench. The lower-layer and read-only
bind controls isolated two separate qualification blockers. Investigations
are paused while conventional administration proceeds.

### Hosted overlay stalls before Inference starts

A native DOS probe on the x86_64 hosted bench printed “before Open” and
timed out on the 23,157,416-byte lower-layer library. The probe opened and
read 64 bytes successfully when the identical library was bound read-only
over a placeholder in the merged view. This control enabled eight preliminary
Passarela E7 checks covering direct and resolved GGUF, Piper PCM and the ORT
resource estimate. The regular hosted deployment and native qualification
remain pending.
[Passarela BUG-0002 and evidence](https://github.com/JJDSNT/aros-modelhub/blob/main/AI_context/bugs.md#bug-0002--aros-hosted-stalls-while-opening-inference-through-the-overlay-lower-layer)

### ISSUE-0029 — a second independent resident consumer fails

In the original hosted reproduction, one Shell command opened Inference,
queried or loaded a model, and exited with the library resident. A second
command could hang or trap in the `posixc.library` CRT wrapper during its own
model operation. Contrasting runs with expunge between consumers passed.
Final resident lifetime qualification of the recovered CRT-owner variant,
along with E7 promotion and engine-backed Zune compatibility, remains open.

### ISSUE-0029 AI-free owner experiment

The original comparison between Shell commands and separate `Run` processes
isolated the reused per-task posixc base. The original `pbase` experiments
observed the same base with `umask(0123)` retained by a later Shell program,
and separate processes retained their own default mask. The recovered owner
variant creates an orphaned process before opening posixc and adopting its
stdc/stdcio bases. Backend state stays shared. The experiment now exercises
that implementation with a minimal library, without linking any AI backend.

With the legacy link, two later commands in the Shell observed `0123`.
With the owner link, every consumer observed `022`. Both `Run` processes
held the library open concurrently before reading the allocation left by
the first consumer. The owner run also freed that allocation, expunged
from a different task, reopened, reused state and expunged again. The
reproduction uses `tests/issue-0029/hosted.py SDK GENMODULE`. A development
run with an invalid DOS formatting argument list is retained separately;
its trap predates the measured test. The owner reply port now lives on the
waiting caller's stack, so shutdown can contact the owner even when it cannot
allocate another signal.

The minimal test qualifies base ownership and shared allocation lifetime.
Operations inside posixc can still resolve dependencies through calling-task
storage. Backend-specific validation and E7 acceptance remain open.
[Legacy result](research/evidence/issue-0029/minimal-legacy.log) ·
[Owner result](research/evidence/issue-0029/minimal-owner.log)

### Integration plan after the owner experiment

1. Retain the orphaned process as the long-lived owner of the C bases.
   Keep the INIT/EXIT ordering around constructors and destructors and the
   allocation-free Expunge handshake. Keep model, backend and pool state
   shared across clients.
2. Audit which operations actually resolve CRT bases through TaskStorage.
   Instrument both supplied bases and calling-task bases during init,
   query/load, allocation/free, execution, callbacks and cleanup. Include
   backend pthreads and the existing Inference workers. Cover stdio,
   descriptor I/O, errno, allocator provenance and callbacks with caller
   affinity or reentrancy constraints.
3. Reuse the existing worker message and shutdown patterns where their
   ownership fits. Route context-dependent operations to a library-owned
   context. Evaluate starting backend-facing workers from the CRT owner
   so inherited task storage refers to live bases. Keep client-owned
   request bookkeeping, completion signals and cancellation semantics.
   Avoid a global request queue that would make callbacks or independent
   workers wait for themselves. Verify lock order and owner shutdown.
4. Run real GGUF scalar/AVX2 and ORT resident sequences with no expunge
   between consumers. Cover same Shell task, separate Run commands,
   concurrent requests, shared-model reuse, resource release, worker
   join, Expunge and re-open. Then re-run Passarela CLI and Zune
   compatibility, catalog lease lifetime and direct load without Passarela.

An incremental dialogue link replaced only runtime-crt.o using the
last qualified stage's other objects and cached archives. Candidate SHA-256:
`4442a1a7eeb33d122afd5c4a35905a5672aff4610bba10e64da28387df48bdaa`.
The binary is staged under
`.inference-build/express-ii/owner-2e5c0ed/stage`. Runtime qualification
for this dialogue binary has not been performed.
