# ISSUE-0026 — Build system evolution: granular cache invalidation

Status: registered for future evaluation by the owner, 2026-12-13;
diagnosis and alternatives added the same day at the owner's request.
Scheduled by the owner (2026-12-13) as the next aros-inference increment,
after the current conversational increment closes; not to be started
before then. It changes neither the
roadmap nor the current build, and it does not block the voice worker
qualification or the conversational increment, which keep priority.

## Principle

A change to an independent component must not invalidate the artifacts
of a backend whose effective inputs are unchanged. The reverse holds as
strictly: a cache is never reused when it might yield an incompatible or
outdated artifact.

## Scope

The build system as a whole, not only ONNX Runtime. inference.library
will gain backends, engines, operator and compute profiles and
architectures (llama.cpp variants, ncnn, ORT profiles, WebRTC, SpeexDSP,
the voice clients and helpers, and later ones). The solution must keep
each of them rebuilt only when its own inputs or its dependencies
change, and scale with their number.

## Observation

Editing `build_support/driver.py` invalidated every hosted stage, twice.
The second time, on 2026-12-12, a change that only added the voice worker
to the dialogue client build rebuilt the ONNX Runtime CPU runtime
(506 build steps, about 40 minutes) with no change to its sources,
patches or configuration. As engines, backends, compute profiles and
architectures are added, the cost of such rebuilds grows.

## Initial reading of the mechanism

Read on 2026-12-13, without testing. To be confirmed before any proposal.

- `fingerprint(paths, values)` hashes the contents of the listed files
  and some values, and the key names the work directory.
- `driver.py` itself is an input of the profile keys, of the shared
  ports key used by the language and dialogue profiles (with all of
  `ports/*.py`, `build-llama.sh` and the static patch), and of the voice
  client key. Any edit to the build orchestration therefore changes all
  of them, even when the produced binaries cannot change.
- The ONNX Runtime work tree has its own key from the ORT port inputs,
  `ports/sources.tsv` and the SDK key, without `driver.py`. Yet the
  rebuild happened in a new `ort-runtime-…` directory. Why that key or
  path changed is not yet known, and finding it is the first step.
- Only one llama.cpp variant, AVX2, enters the keys explicitly. The
  other profile differences come in through the profile name.

## Recurrence and cause of the ORT rebuild (2026-12-13)

Observed during voice step B, from the build log and the work
directories, without changing the build:

- Step B edited `driver.py` and `experiments.py` (adding the audio
  process to the WebRTC stage and the worker). Both are inputs of every
  profile key, so `dialogue-ort` got a new work directory although none
  of its own inputs changed. The WebRTC stage did have changed inputs.
- The shared `ort-runtime-…` key did not change
  (`ort-runtime-042f028700cad2e8d600` was reused): its inputs exclude
  `driver.py`, as read before.
- The rebuild comes from the shared tree switching operator profiles.
  Control, jvscribe, piper and dialogue all build in the same tree with
  different `--include_ops_by_config` lists. On each update ORT's
  operator reduction rewrites `cpu_execution_provider.cc` and
  `op_kernel_type_control_overrides.inc` for the requested profile
  (logged as "substituted with reduced op version"), and Ninja then
  recompiles the dependent objects (194 steps here). The previous build
  in this tree was `jvscribe-ort` (05:23), so the operator set really
  changed when `dialogue-ort` ran; `piper-ort` follows in the same build
  and switches it again.
- The same pattern appears in the earlier work directories of the day:
  piper-ort at 03:40, 04:04 and 04:26, dialogue-ort at 03:59 and 04:22,
  jvscribe-ort at 04:15 and 05:23, each after an edit to `driver.py`.

### Diagnosis

Two independent causes add up:

1. **Orchestration in every key.** Profile keys hash whole
   orchestration files (`driver.py`, `experiments.py`), so editing the
   inputs or steps of one component changes the keys of all of them.
2. **One ORT tree for several operator profiles.** The incremental ORT
   tree is shared by profiles with different operator lists; every
   profile switch rewrites the reduced kernel sources and recompiles
   their dependents, even with an unchanged key.

Not yet confirmed: whether the 2026-12-12 rebuild in a new
`ort-runtime-…` directory had another cause (a change to an ORT input
or to the SDK key).

### Evidence

- Build log of step B (2026-12-13): the WebRTC stage rebuilt in a new
  directory (expected, its inputs changed); `dialogue-ort` started in
  the new `dialogue-ort-0276f6d8e4a1cac50960`; ORT reconfigured
  `ort-runtime-042f028700cad2e8d600` with the dialogue operator list,
  logged the two "substituted with reduced op version" files and ran
  194 compile steps.
- Work directory timestamps listed above, one new profile directory per
  `driver.py` edit through the day.
- Code: the profile key in `build_support/driver.py` (hashing
  `driver.py`, `experiments.py`, `ports/sources.tsv`, `ports/acquire.py`,
  `ports/prepare.py` and the profile inputs), the ORT key from
  `ORT_INPUTS` and `ports/sources.tsv`, and `configure()` in
  `ports/onnxruntime/build.py` passing `--include_ops_by_config` for the
  profile.

## Proposed alternatives

Both are to be evaluated together, not chosen now.

### A. Keys from declared effective inputs

Each component's key covers only what can change its artifact: its
sources, patches, configuration, flags, toolchain and SDK, and the keys
of its dependencies (transitive invalidation). The tables of inputs and
the shared orchestration code leave the hashed set, or enter it only
through the part that applies to the component (for example a
per-component declaration in a data file, whose entry is hashed). A
manifest of the hashed inputs is kept next to each work directory, so a
rebuild can report the input whose digest changed. A full rebuild stays
available for qualification and diagnosis.

### B. Independent ORT trees per operator profile

Keep one incremental ORT tree per operator profile, keyed by the ORT
inputs, the SDK and that profile's operator configuration, so switching
profiles no longer rewrites and recompiles kernels. To evaluate later:

- **Storage:** the size of one ORT tree times the number of profiles
  (four today), against the shared tree. Old trees are pruned since
  [ISSUE-0030](ISSUE-0030.md): a family keeps its two most recently used
  directories and every published or used one.
- **Reuse:** which parts are identical across profiles (dependencies
  such as abseil, protobuf and flatbuffers, the framework and the
  common providers) and can be shared safely, for example as a common
  dependency build, versus the per-profile kernel sets.
- **Build time:** measured time saved in typical sequences (one
  profile, all profiles, a profile switch), against the current
  alternation.

The same question applies to any other backend whose build is
parameterized by a profile (llama.cpp variants, future backends): the
general rule is one cache per distinct effective configuration, with
shared parts factored only when proven identical.

## Goals for the evaluation

Correctness, reliability and reproducibility come first. A cache is
never kept when it might yield an incompatible or outdated artifact.

- Separate caches by engine, backend, architecture and build profile.
- Identify the inputs each artifact actually depends on.
- Distinguish changes to build orchestration from changes that alter the
  produced binaries.
- Use a fingerprint per component, covering sources, patches,
  toolchain, SDK, flags, configuration and relevant dependencies.
- Reuse intermediate artifacts safely between compatible profiles.
- Invalidate transitively when a relevant dependency changes.
- Keep an explicit full rebuild for qualification and diagnosis.
- Report why a cache was invalidated, for example the input whose
  digest changed.

## Approach

First investigate the current mechanism and the causes of the broad
invalidation, then compare alternatives that keep the present
guarantees. Possible directions include a key per component from its
declared inputs and its dependencies' keys, a recorded manifest of
inputs next to each work directory for diagnosis, and moving helper
code that cannot affect outputs out of the hashed inputs. Only after
that, propose an implementation for review.
