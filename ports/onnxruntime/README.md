# ONNX Runtime on AROS hosted x86_64

This recipe builds the CPU-only Linux reference and the statically linked AROS executable for the same dynamic INT64 control graph. Both ORT-format loading paths passed on hosted x86_64 with the central SDK. [Native results and limits](../../AI_context/research/2026-12-10-ort-aros-platform.md#native-cpu-control)

## Inputs

- ONNX Runtime v1.20.1, commit `5c1b7ccbff7e5141c1da7a9d963d660e5741c319`. [Source and dependency lock](sources.tsv)
- Linux x86_64 host with CPython 3.11, C and C++ compilers, CMake, Ninja, curl, GNU tar, unzip, patch and GNU time. The reference used Python 3.11.15, GCC 13.3.0 and CMake 3.28.3. The source lock provides host protoc 21.12. Target libraries are compiled separately.
- AROS hosted x86_64 GCC 10.5.0 and the matching image's `Developer` sysroot. The qualified image and SDK come from JJDSNT/AROS commit `cf305037adbc34dbe47cc1777f2a560eda58232d`. Use the qualified central compiler wrappers and their matching Developer SDK. [Toolchain policy](https://github.com/JJDSNT/aros-matter/blob/main/docs/toolchain-policy.md)
- The experimental cross build applies the tracked patches to fresh ORT, Abseil and nsync source trees. The nsync patch sizes its private semaphore storage for the hosted x86_64 mutex and condition variable and preserves its upstream compile-time size check. The toolchain file selects the AROS profile explicitly. The build retains exceptions, uses Basic minimal, disables ML and contrib ops, and uses the tracked Add operator/type manifest. The JVscribe manifest remains separate. [JVscribe operator manifest](../../AI_context/research/evidence/jvscribe-native/jvscribe-ort-ops.config)

## Rebuild from the repository root

```sh
work="$PWD/.voice-work/ort-rebuild"
python3.11 -m venv "$work/venv"
py="$work/venv/bin/python"
"$py" -m pip install --require-hashes --only-binary=:all: -r ports/onnxruntime/fixture-requirements.txt

"$py" ports/onnxruntime/build.py fetch --work "$work"
"$py" ports/onnxruntime/build.py host --work "$work" --jobs 8 --probe
pair=$(realpath "$HOME/aros-sdk/hosted-x86_64/current")
"$py" ports/onnxruntime/build.py aros --work "$work" --jobs 4 \
  --cc "$pair/bin/x86_64-aros-gcc" --cxx "$pair/bin/x86_64-aros-g++" \
  --sdk "$pair/guest/Developer"
```

The fetch step verifies all archives by SHA-256. The ORT source archive alone is about 230 MiB. The fetch step can run with system Python 3.11 or newer before the build environment is installed. For a disconnected build, place the verified archives in `$work/archives` with the lock ID and original archive suffix, for example `ort.tar.gz` and `protobuf.zip`. The driver checks cached files again and supplies the archives to CMake as a local mirror of upstream URLs. To change the recipe, inputs or SDK, use a fresh work directory. The previous directory can serve as a verified archive cache.

The Linux build writes `host/MinSizeRel/libonnxruntime.so.1.20.1`. With `--probe`, it generates the Fixed ORT package using the pinned Python ONNX and ORT wheels, checks the generated files against `fixture.sha256`, runs both INT64 lengths in the same session and verifies that Basic minimal rejects a direct ONNX file. The probe reports CPU time and peak process RSS. The standalone `fixture` command generates and verifies the same inputs without compiling.

The AROS build stages standalone C and C++ platform controls in the aros directory. The static graph probe is aros/MinSizeRel/ort-native-probe. It links the qualified SDK and compiler runtime archives through the normal compiler driver.

The AROS environment uses the existing ORT POSIX paths for file reads, sizing, clocks and thread creation. It reports unsupported operations for POSIX shared-object loading, mapping and recursive deletion. The existing ORT external-data path falls back to a checked read when mapping fails. Treatment of explicit CPU affinity is separate from default thread selection. The control graph uses one thread and a statically registered CPU provider.

## Run the platform controls

Use a writable copy of the matching guest and prepare the fixture first. The hosted runner writes its Startup-Sequence.

```sh
guest=/path/to/writable/guest
"$py" ports/onnxruntime/build.py fixture --work "$work"
cp "$work/aros/ort-platform" "$guest/C/"
cp "$work/aros/ort-platform-cpp" "$guest/C/"
cp "$work/fixture/dynamic-int64.ort" "$guest/"
"$py" tests/e3/run_hosted.py --timeout 15 "$guest" "$work/platform-boot.log" \
  'FailAt 21' 'C:ort-platform >SYS:ort-platform.log SYS:dynamic-int64.ort'
cat "$guest/ort-platform.log"

for mode in threads exceptions; do
  "$py" tests/e3/run_hosted.py --timeout 12 "$guest" "$work/$mode-boot.log" \
    'FailAt 21' 'Stack 65536' \
    "C:ort-platform-cpp >SYS:ort-platform-$mode.log $mode"
  cat "$guest/ort-platform-$mode.log"
done
```

The C control checks file operations, alignment and monotonic timing. The C++ control checks thread join and destruction, and verifies that catching an exception runs the RAII destructor. [Historical SDK mismatch](../../AI_context/issues/ISSUE-0025.md)

After a successful native link, run both loading paths against the same fixture. The runner checks positive graph and memory markers and restores the guest Startup-Sequence.

```sh
"$py" ports/onnxruntime/build.py fixture --work "$work"
"$py" ports/onnxruntime/run-native.py "$work" "$guest"
```

Each run must report lengths 1 and 5, exact INT64 results and guest free memory before session creation, with the session live and after releasing it. The free-memory snapshots are guest-wide and exclude memory consumed before the process's first sample. The driver reports the file size of the linked executable.

## Licenses and notices

The source lock records the principal license for each native dependency. Full text and attribution stay with the exact pinned sources.

- ORT includes `LICENSE` and `ThirdPartyNotices.txt`. Eigen includes `COPYING.README` and the associated `COPYING.*` texts. Preserve per-file notices in both trees.
- Abseil, FlatBuffers, nsync, GSL, ONNX, protobuf, cpuinfo, RE2, SafeInt and utf8_range include `LICENSE`. Also retain ONNX's `LICENSES/`, and `deps/clog/LICENSE` for CLOG, which is built from the same cpuinfo archive. Howard Hinnant date uses `LICENSE.txt`, nlohmann/json uses `LICENSE.MIT` and Boost.MP11 headers identify the Boost Software License 1.0.
- Keep `readme.txt` from the protoc distribution and the matching protobuf `LICENSE`. The [Python lock](fixture-requirements.txt) records exact PyPI wheels and SHA-256 hashes for the Linux host. Consult each wheel's `.dist-info` notices and metadata, including the bundled library notices in NumPy and ONNX Runtime.
- Review the applicable AROS SDK and GCC runtime notices before distributing linked target binaries. The recipe provides project build inputs. Third-party source archives, wheels and AROS binaries are fetched or supplied separately.
