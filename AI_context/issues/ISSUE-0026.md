# ISSUE-0026 — Granular build cache invalidation

Status: registered for future evaluation by the owner, 2026-12-13. Not
scheduled. It changes neither the roadmap nor the current build, and it
does not block the voice worker qualification.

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
