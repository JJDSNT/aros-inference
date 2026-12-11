# ONNX Runtime on AROS hosted x86_64

ONNX Runtime 1.20.1 is the integrated CPU backend for the optional `stt` and `tts` library profiles. This recipe also builds the standalone CPU-only Linux reference and the statically linked AROS executable for a dynamic INT64 Add graph. Both ORT-format loading paths passed with exact outputs on hosted x86_64 with the central SDK. [Native results and limits](../../AI_context/research/2026-12-10-ort-aros-platform.md#native-cpu-control)

## Inputs

- ONNX Runtime v1.20.1, commit `5c1b7ccbff7e5141c1da7a9d963d660e5741c319`. [Source and dependency lock](sources.tsv)
- Linux x86_64 host with CPython 3.11, C and C++ compilers, CMake, Ninja, curl, GNU tar, unzip, patch and GNU time. The reference used Python 3.11.15, GCC 13.3.0 and CMake 3.28.3. The source lock provides host protoc 21.12. Target libraries are compiled separately.
- AROS hosted x86_64 GCC 10.5.0 and the matching image's `Developer` sysroot. The qualified image and SDK come from JJDSNT/AROS commit `cf305037adbc34dbe47cc1777f2a560eda58232d`. Use the qualified central compiler wrappers and their matching Developer SDK. [Toolchain policy](https://github.com/JJDSNT/aros-matter/blob/main/docs/toolchain-policy.md)
- The experimental cross build applies the tracked patches to fresh ORT, Abseil and nsync source trees. The nsync patch sizes its private semaphore storage for the hosted x86_64 mutex and condition variable and preserves its upstream compile-time size check. The toolchain file selects the AROS profile explicitly. The build retains exceptions, uses Basic minimal, disables ML and contrib ops, and uses the tracked Add operator/type manifest. The separate JVscribe build selects the operator and type set from its Basic Fixed ORT package. [JVscribe operator manifest](jvscribe.config)

## Rebuild from the repository root

```sh
work="$PWD/.voice-work/ort-rebuild"
python3.11 -m venv "$work/venv"
py="$work/venv/bin/python"
"$py" -m pip install --require-hashes --only-binary=:all: -r ports/onnxruntime/fixture-requirements.txt

"$py" ports/onnxruntime/build.py fetch --work "$work"
"$py" ports/onnxruntime/build.py host --work "$work" --jobs 8 --probe
```

The fetch step verifies all archives by SHA-256. The ORT source archive alone is about 230 MiB. The fetch step can run with system Python 3.11 or newer before the build environment is installed. For a disconnected build, place the verified archives in `$work/archives` with the lock ID and original archive suffix, for example `ort.tar.gz` and `protobuf.zip`. The driver checks cached files again and supplies the archives to CMake as a local mirror of upstream URLs. To change the recipe, inputs or SDK, use a fresh work directory. The previous directory can serve as a verified archive cache.

The Linux build writes `host/MinSizeRel/libonnxruntime.so.1.20.1`. With `--probe`, it generates the Fixed ORT package using the pinned Python ONNX and ORT wheels, checks the generated files against `fixture.sha256`, runs both INT64 lengths in the same session and verifies that Basic minimal rejects a direct ONNX file. The probe reports CPU time and peak process RSS. The standalone `fixture` command generates and verifies the same inputs without compiling.

For the native build, run `make hosted-x86_64-onnxruntime` from the
repository root. It uses the central pair, verifies the pinned build-time
FlatBuffers wheel and stages the native controls in
`.inference-build/hosted-x86_64/onnxruntime/C/`.
[Project build guide](../../docs/build.md)

The AROS build stages standalone C and C++ platform controls in the aros directory. The static graph probe is aros/MinSizeRel/ort-native-probe. It links the qualified SDK and compiler runtime archives through the normal compiler driver.

The AROS environment uses the existing ORT POSIX paths for file reads, sizing, clocks and thread creation. It reports unsupported operations for POSIX shared-object loading, mapping and recursive deletion. The existing ORT external-data path falls back to a checked read when mapping fails. Treatment of explicit CPU affinity is separate from default thread selection. The control graph uses one thread and a statically registered CPU provider.

## Native regression

Run `make check-hosted-x86_64-onnxruntime` to build and boot the native
control with the verified synthetic graph. It checks ORT file and buffer
loading, exact INT64 results at lengths 1 and 5, and guest-wide memory
snapshots. The snapshots exclude memory consumed before the first
sample. The independent platform probe binaries are also staged for
diagnostics.

## JVscribe graph profile

Use `make hosted-x86_64-jvscribe-ort` for the standalone graph executable
and `make check-hosted-x86_64-jvscribe-ort` for the two native replay
controls. The standalone runs matched the Linux transcripts and all CTC
frame decisions on the corrected hosted kernel. [Standalone evidence](../../AI_context/research/2026-12-10-jvscribe-ort-aros.md)

The tracked manifest covers the Basic Fixed ORT package and
its subgraphs. The test regenerates that package from the digest-locked
ONNX input using the pinned Linux toolchain and checks its operator and
type list. The opt-in `make hosted-x86_64-stt` profile links the same
reduced runtime as a backend of inference.library. Project clients use
the library’s named tensor contract without linking the probe. [Build and test requirements](../../docs/build.md)

## Piper Faber graph profile

`make hosted-x86_64-tts` links the Basic minimal CPU runtime with the
[Faber operator and type manifest](piper.config). It uses the same
named tensor backend as the STT profile. The Make test regenerates the ORT
package from the locked ONNX model, prepares prephonemized controls with
the pinned Linux Piper frontend and compares the native PCM with Linux.
[Build and test requirements](../../docs/build.md)

## Licenses and notices

The source lock records the principal license for each native dependency. Full text and attribution stay with the exact pinned sources.

- ORT includes `LICENSE` and `ThirdPartyNotices.txt`. Eigen includes `COPYING.README` and the associated `COPYING.*` texts. Preserve per-file notices in both trees.
- Abseil, FlatBuffers, nsync, GSL, ONNX, protobuf, cpuinfo, RE2, SafeInt and utf8_range include `LICENSE`. Also retain ONNX's `LICENSES/`, and `deps/clog/LICENSE` for CLOG, which is built from the same cpuinfo archive. Howard Hinnant date uses `LICENSE.txt`, nlohmann/json uses `LICENSE.MIT` and Boost.MP11 headers identify the Boost Software License 1.0.
- Keep `readme.txt` from the protoc distribution and the matching protobuf `LICENSE`. The [Python lock](fixture-requirements.txt) records exact PyPI wheels and SHA-256 hashes for the Linux host. Consult each wheel's `.dist-info` notices and metadata, including the bundled library notices in NumPy and ONNX Runtime.
- Review the applicable AROS SDK and GCC runtime notices before distributing linked target binaries. The recipe provides project build inputs. Third-party source archives, wheels and AROS binaries are fetched or supplied separately.
