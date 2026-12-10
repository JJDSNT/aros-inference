# ISSUE-0024 — Reproducibility backlog for earlier external ports

Status: deferred. The owner approved a permanent repository-based reproducibility requirement. This issue records earlier gaps for later regularization. Existing qualification evidence remains applicable to its recorded scope. [Port requirement](../../docs/aros-port-reproducibility.md)

| Earlier component | Versioned baseline | Follow-up |
|---|---|---|
| ncnn, E1 and later consumers | The build script, verified release archive reference, reduced configuration and SDK assumptions are documented. | Add scripted acquisition and a clean-checkout run of the qualified build. Check provenance of the SDK/GCC inputs and the local runtime unwind object built from matching AROS GCC sources. [E1 recipe](../../docs/build-e1.md) |
| llama.cpp, E4 | Build scripts and the static AROS patch are tracked. | Audit archive acquisition, SDK and compiler-runtime inputs, and notice collection as one clean replay procedure. [E4 recipe](../../tests/e4/README.md) |
| WebRTC AEC3 and VAD | The AEC3 script verifies two archives supplied by the caller and applies tracked WebRTC and Abseil patches. VAD lists the required compilation units. | Add scripted acquisition and verify the complete AEC3/VAD recipes from an empty work directory, including dependency notice locations. [Voice benches](../../tests/voice/README.md) |
| SpeexDSP, fixed and floating point | Both configurations and the upstream archive hash are documented. | Add a tracked fetch and build entry point for both variants. Audit the exact native build flags and license/notice locations against the qualified artifacts. [Voice benches](../../tests/voice/README.md) |

Regularize these components in their own increments with fresh acquisition, build and smoke evidence. ONNX Runtime is tracked separately under ISSUE-0022 and serves as the first recipe under the new requirement.
