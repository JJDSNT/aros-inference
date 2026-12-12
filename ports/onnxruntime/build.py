#!/usr/bin/env python3
"""Build the pinned ORT host reference and native AROS probe."""
import argparse
import hashlib
import subprocess
import sys
from importlib.util import find_spec
from pathlib import Path
from tempfile import TemporaryDirectory

PORT = Path(__file__).resolve().parent
ROOT = PORT.parents[1]
MANIFEST = PORT / "dynamic-int64.required_operators_and_types.config"


def run(*args, **kwargs):
    subprocess.run([str(arg) for arg in args], check=True, **kwargs)


def checksum(path):
    with path.open("rb") as archive:
        return hashlib.file_digest(archive, "sha256").hexdigest()


def fetch(work):
    cache = work / "archives"
    cache.mkdir(parents=True, exist_ok=True)
    sources = {}
    for line in (PORT / "sources.tsv").read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        name, url, digest, _license = line.split("\t")
        suffix = ".zip" if url.endswith(".zip") else ".tar.gz"
        path = cache / (name + suffix)
        if not path.is_file():
            partial = path.with_suffix(".part")
            run("curl", "--fail", "--location", "--silent", "--show-error",
                "--retry", "2", "--output", partial, url)
            if checksum(partial) != digest:
                raise ValueError(f"SHA-256 mismatch for {url}")
            partial.replace(path)
        if checksum(path) != digest:
            raise ValueError(f"SHA-256 mismatch for {path}")
        sources[name] = (url, path)
    return sources


def unpack(archive, destination, *, strip=False, patches=()):
    patch_stamp = "".join(f"{checksum(PORT / patch)}  {patch}\n" for patch in patches)
    if destination.exists():
        if patches and (destination / ".aros-patch-sha256").read_text() != patch_stamp:
            raise ValueError(f"Patch changed for {destination}. Use a fresh --work directory.")
        return
    destination.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=destination.parent) as temporary:
        stage = Path(temporary) / "unpack"
        stage.mkdir()
        if archive.suffix == ".zip":
            run("unzip", "-q", archive, "-d", stage)
        else:
            run("tar", "-xf", archive, "-C", stage)
        if strip:
            [tree] = stage.iterdir()
        else:
            tree = stage
        for patch in patches:
            with (PORT / patch).open("rb") as changes:
                run("patch", "--batch", "--forward", "--fuzz=0", "-p1", "-d", tree,
                    stdin=changes)
        if patches:
            (tree / ".aros-patch-sha256").write_text(patch_stamp)
        tree.rename(destination)


def prepare(work, sources, cross):
    build = work / ("aros" if cross else "host")
    source = build / "source"
    ort = source / "onnxruntime"
    patches = ("aros-ort-1.20.1-experiment.patch", "aros-env-experiment.patch") if cross else ()
    unpack(sources["ort"][1], ort, strip=True, patches=patches)
    eigen = source / "eigen"
    unpack(sources["eigen"][1], eigen, strip=True)
    protoc = source / "protoc"
    unpack(sources["protoc_linux_x64"][1], protoc)
    for name, (url, archive) in sources.items():
        if name in {"ort", "eigen", "protoc_linux_x64"}:
            continue
        mirror = ort / "mirror" / url.removeprefix("https://")
        mirror.parent.mkdir(parents=True, exist_ok=True)
        if not mirror.exists():
            mirror.symlink_to(archive)
    definitions = {
        "onnxruntime_BUILD_UNIT_TESTS": "OFF",
        "ONNX_CUSTOM_PROTOC_EXECUTABLE": protoc / "bin/protoc",
        "CMAKE_FIND_USE_PACKAGE_REGISTRY": "OFF",
        "CMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY": "OFF",
        "FETCHCONTENT_TRY_FIND_PACKAGE_MODE": "NEVER",
        "CMAKE_DISABLE_FIND_PACKAGE_Eigen3": "ON",
        "onnxruntime_USE_PREINSTALLED_EIGEN": "ON",
        "eigen_SOURCE_PATH": eigen,
    }
    if cross:
        abseil = source / "abseil"
        unpack(sources["abseil_cpp"][1], abseil, strip=True,
               patches=("aros-abseil-elf-experiment.patch",))
        definitions["FETCHCONTENT_SOURCE_DIR_ABSEIL_CPP"] = abseil
        nsync = build / "MinSizeRel/_deps/google_nsync-src"
        unpack(sources["google_nsync"][1], nsync, strip=True,
               patches=("aros-nsync-storage.patch",))
        definitions["FETCHCONTENT_SOURCE_DIR_GOOGLE_NSYNC"] = nsync
    return build, ort, definitions


def configure(args, build, ort, definitions):
    options = []
    if args.mode == "host":
        options.append("--build_shared_lib")
    else:
        definitions.update({
            "CMAKE_TOOLCHAIN_FILE": PORT / "aros-x86_64.cmake",
            "CMAKE_SYSROOT": args.sdk.resolve(strict=True),
            "CMAKE_C_COMPILER": args.cc.resolve(strict=True),
            "CMAKE_CXX_COMPILER": args.cxx.resolve(strict=True),
            "AROS_ORT_PROBE_CMAKE": PORT / "aros-probe.cmake",
            "AROS_ORT_PROBE_DIR": ROOT / "tests/voice",
            "AROS_ORT_PROFILE": args.profile,
            "FLATBUFFERS_BUILD_FLATC": "OFF",
        })
    manifest = MANIFEST if args.profile == "control" else PORT / f"{args.profile}.config"
    run(sys.executable, ort / "tools/ci_build/build.py", "--build_dir", build,
        "--config", "MinSizeRel", "--cmake_generator", "Ninja",
        "--minimal_build", "--disable_ml_ops", "--disable_contrib_ops",
        "--enable_reduced_operator_type_support", "--include_ops_by_config",
        manifest, "--skip_tests", "--skip_submodule_sync", "--update",
        *options, "--cmake_extra_defines",
        *(f"{key}={value}" for key, value in definitions.items()), cwd=ort)


def probe_host(build, ort, fixture):
    config = build / "MinSizeRel"
    probe = build / "ort-port-probe"
    run("cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", ort / "include/onnxruntime/core/session",
        ROOT / "tests/voice/ort_port_probe.c", ROOT / "tests/voice/ort_bound_run.c",
        "-L", config, f"-Wl,-rpath,{config}", "-lonnxruntime", "-o", probe)
    runtime = config / "libonnxruntime.so.1.20.1"
    print(f"{runtime.stat().st_size} bytes {runtime}", flush=True)
    run("/usr/bin/time", "-f", "max_rss_kib=%M", probe, fixture / "dynamic-int64.ort")
    run("/usr/bin/time", "-f", "max_rss_kib=%M", probe, "--file", fixture / "dynamic-int64.ort")
    result = subprocess.run([str(probe), str(fixture / "dynamic-int64.onnx")],
                            capture_output=True, text=True)
    if not result.returncode or "ONNX format model is not supported" not in result.stderr:
        raise ValueError(f"Unexpected direct ONNX result: {result.stderr}")
    print(result.stderr.strip())


def platform_flags(args):
    return [f"--sysroot={args.sdk.resolve()}", "-O2", "-Wa,-mrelax-relocations=no"]


def platform_probes(args, build, ort):
    common = [*platform_flags(args), "-Wall", "-Wextra", "-Werror"]
    tests = ROOT / "tests/voice"
    run(args.cc.resolve(), *common, "-std=gnu11", "-D_POSIX_C_SOURCE=200112L",
        tests / "ort_platform_probe.c", "-o", build / "ort-platform")
    run(args.cxx.resolve(), *common, "-std=gnu++17",
        tests / "ort_platform_cpp_probe.cpp", "-lpthread", "-o", build / "ort-platform-cpp")
    for name in ("ort_port_probe", "ort_bound_run"):
        run(args.cc.resolve(), *common, "-std=gnu11", "-I",
            ort / "include/onnxruntime/core/session", "-c", tests / f"{name}.c",
            "-o", build / f"{name}.o")


def make_fixture(work):
    fixture = work / "fixture"
    run(sys.executable, ROOT / "tests/voice/ort_port_fixture.py", fixture)
    for line in (PORT / "fixture.sha256").read_text().splitlines():
        digest, name = line.split()
        if checksum(fixture / name) != digest:
            raise ValueError(f"Generated fixture differs: {name}")
    generated_manifest = fixture / MANIFEST.name
    for candidate in (MANIFEST, generated_manifest):
        if not candidate.is_file():
            raise ValueError(f"Missing operator manifest: {candidate}")
    locked = [line for line in MANIFEST.read_text().splitlines() if not line.startswith("#")]
    generated = [line for line in generated_manifest.read_text().splitlines()
                 if not line.startswith("#")]
    if locked != generated:
        raise ValueError("Generated operator manifest differs from the tracked manifest")
    return fixture


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["fetch", "fixture", "host", "aros"])
    parser.add_argument("--work", required=True, type=Path)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--cc", type=Path, help="AROS cross C compiler")
    parser.add_argument("--cxx", type=Path, help="AROS cross C++ compiler")
    parser.add_argument("--sdk", type=Path, help="AROS Developer sysroot")
    parser.add_argument("--probe", action="store_true", help="Run the host graph after linking")
    parser.add_argument("--profile", choices=["control", "jvscribe", "piper", "dialogue"], default="control")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("Use positive --jobs")
    if args.mode == "aros" and not all((args.cc, args.cxx, args.sdk)):
        parser.error("Supply --cc, --cxx and --sdk for AROS")
    if args.profile != "control" and args.mode != "aros":
        parser.error("Voice profiles are available in AROS mode")
    if args.probe and args.mode != "host":
        parser.error("--probe is available with host mode")
    if args.mode != "fetch" and find_spec("flatbuffers") is None:
        parser.error("Install the pinned Python dependencies from fixture-requirements.txt")
    work = args.work.resolve()
    if args.mode == "fixture":
        make_fixture(work)
        return
    sources = fetch(work)
    if args.mode == "fetch":
        return
    cross = args.mode == "aros"
    build, ort, definitions = prepare(work, sources, cross)
    if cross:
        if args.profile == "control":
            platform_probes(args, build, ort)
    configure(args, build, ort, definitions)
    command = ["cmake", "--build", build / "MinSizeRel", "--parallel", args.jobs]
    if cross:
        run(*command, "--target", "ort-native-probe")
        print(f"{(build / 'MinSizeRel/ort-native-probe').stat().st_size} bytes ort-native-probe")
    else:
        run(*command, "--target", "onnxruntime")
        if args.probe:
            probe_host(build, ort, make_fixture(work))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
