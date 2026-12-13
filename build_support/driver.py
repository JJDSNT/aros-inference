#!/usr/bin/env python3
"""Execute the dependency graph behind the project Makefile."""
import argparse
import fcntl
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SUPPORT = ROOT / "build_support"
BUILD = ROOT / ".inference-build"
sys.path.insert(0, str(ROOT / "ports"))
from prepare import prepare
from experiments import INPUTS, ORT_INPUTS, ORT_PROFILES, build_port

PROFILES = {f"hosted-x86_64-{name}": name for name in ("core", "language", "stt", "tts", "dialogue", *INPUTS)}
FLAGS = "-fno-pic -fno-pie -Wa,-mrelax-relocations=no"


# Content-keyed work directories (ISSUE-0030). A new key never reuses an old
# directory, so superseded ones are collected after each build: a directory
# is kept when a published stage lies in it, when this build used it, or
# when it is among the two most recently used of its family (the name
# without the key), which keeps an incremental tree and its predecessor.
KEYED = re.compile(r"^(?:(?P<family>.+)-)?[0-9a-f]{20}$")
USED = set()


def keyed(path):
    USED.add(path)
    if path.is_dir():
        os.utime(path)
    return path


def collect(keep=2):
    work = BUILD / "work"
    if not work.is_dir():
        return
    live = {path.resolve() for path in USED}
    for links in (BUILD / "hosted-x86_64", work):
        if links.is_dir():
            live.update(link.resolve() for link in links.iterdir() if link.is_symlink())

    def in_use(path):
        path = path.resolve()
        return any(item == path or path in item.parents for item in live)

    def sweep(parent):
        families = {}
        for path in parent.iterdir():
            if not path.is_symlink() and path.is_dir() and (match := KEYED.match(path.name)):
                families.setdefault(match["family"] or "", []).append(path)
        for paths in families.values():
            paths.sort(key=lambda path: path.stat().st_mtime, reverse=True)
            for path in paths[keep:]:
                if not in_use(path):
                    shutil.rmtree(path)
                    print(f"Superseded build removed: {path.relative_to(BUILD)}", flush=True)

    sweep(work)
    for ports in work.iterdir():
        if not ports.is_symlink() and ports.is_dir() and (match := KEYED.match(ports.name)) and not match["family"]:
            sweep(ports)


def run(*args, **options):
    subprocess.run(args, check=True, **options)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def fingerprint(paths, values=()):
    entries = [(str(path), digest(path)) for path in sorted(set(paths))]
    return hashlib.sha256(json.dumps([entries, list(values)]).encode()).hexdigest()


def validate_pair(path):
    pair = path.resolve(strict=True)
    # A pair qualified for images and later for applications keeps the
    # application manifest apart from the image evidence.
    manifest = pair / "qualification/applications.sha256"
    if not manifest.is_file():
        manifest = pair / "qualification/artifacts.sha256"
    hashes = {}
    for line in manifest.read_text().splitlines():
        expected, filename = line.split(maxsplit=1)
        item = (pair / filename).resolve(strict=True)
        if not item.is_relative_to(pair) or digest(item) != expected:
            raise ValueError(f"Unqualified SDK artifact: {filename}")
        hashes[item] = expected
    # Separate GCC and binutils prefixes, or the single crosstools prefix that
    # an AROS image build installs.
    tools = "gcc/bin" if (pair / "gcc/bin").is_dir() else "crosstools"
    for filename in (f"{tools}/x86_64-aros-gcc", f"{tools}/x86_64-aros-g++",
                     "guest/Developer/lib/libpthread.a", "guest/boot/linux/AROSBootstrap"):
        if (pair / filename).resolve() not in hashes:
            raise ValueError(f"Missing qualification for {filename}")
    dev = pair / "guest/Developer"
    prefix = pair / "bin/x86_64-aros"
    options = {"-dumpmachine": "x86_64-aros", "-dumpfullversion": "10.5.0",
               "-print-sysroot": str(dev)}
    for language in ("gcc", "g++"):
        for option, expected in options.items():
            actual = subprocess.check_output([f"{prefix}-{language}", option], text=True).strip()
            if actual != expected:
                raise ValueError(f"{prefix}-{language} {option}: expected {expected}, got {actual}")
    for option in ("-print-file-name=libgcc.a", "-print-file-name=libstdc++.a",
                   "-print-prog-name=collect-aros"):
        selected = Path(subprocess.check_output([f"{prefix}-g++", option], text=True).strip())
        if selected.resolve() not in hashes:
            raise ValueError(f"Compiler selected an unqualified artifact: {selected}")
    controls = json.loads((pair / "qualification/qualified-pair.json").read_text())
    for name, item in {"compiler": Path(f"{prefix}-g++"), "pthread.h": dev / "include/pthread.h",
                       "spinlock_s.h": dev / "include/aros/types/spinlock_s.h"}.items():
        if digest(item) != controls[name]["sha256"]:
            raise ValueError(f"SDK differs from its qualified pair: {item}")
    key = fingerprint([manifest, dev / "lib/libautoinit.a", Path(f"{prefix}-gcc"),
                       Path(f"{prefix}-g++"), dev / "include/pthread.h"])
    return dev, prefix, key


def build_ncnn(source, output, prefix, jobs, env):
    layers = re.findall(r"^ncnn_add_layer\(([A-Za-z0-9_]+)",
                        (source / "src/CMakeLists.txt").read_text(), re.MULTILINE)
    allowed = {"input", "convolution", "convolutiondepthwise", "relu", "pooling",
               "padding", "flatten", "innerproduct", "softmax"}
    if not allowed <= {layer.lower() for layer in layers}:
        raise ValueError("Pinned ncnn is missing required layers")
    disabled = ("OPENMP THREADS VULKAN RUNTIME_CPU AVX AVX2 AVX512 FMA BUILD_TOOLS "
                "BUILD_EXAMPLES BUILD_BENCHMARK BUILD_TESTS PIXEL INT8 BF16").split()
    layer_flags = {layer.lower(): "ON" if layer.lower() in allowed else "OFF" for layer in layers}
    run("cmake", "-S", source, "-B", output, "-G", "Ninja",
        "-DCMAKE_SYSTEM_NAME=Generic", "-DCMAKE_SYSTEM_PROCESSOR=x86_64",
        f"-DCMAKE_C_COMPILER={prefix}-gcc", f"-DCMAKE_CXX_COMPILER={prefix}-g++",
        "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF", "-DNCNN_DISABLE_PIC=ON",
        f"-DCMAKE_C_FLAGS={FLAGS}", f"-DCMAKE_CXX_FLAGS={FLAGS}",
        *(f"-DNCNN_{feature}=OFF" for feature in disabled),
        *(f"-DWITH_LAYER_{layer}={value}" for layer, value in layer_flags.items()), env=env)
    run("cmake", "--build", output, "--parallel", str(jobs), env=env)


def build_voice_dialogue():
    _, prefix, sdk_key = validate_pair(Path(os.environ["AROS_SDK"]).expanduser())
    apps = ROOT / "apps"
    headers = BUILD / "hosted-x86_64/language/Developer/include"
    # The Shell client and the worker it starts from the same directory.
    programs = {"voice-dialogue": ["voice-dialogue.c", "voice-client.c"],
                "voice-worker": ["voice-worker.c", "voice-sessions.c", "voice-playback.c", "voice-segmenter.c",
                                 "voice-audio-client.c", "voice-wake.c", ROOT / "src/voice/mfcc.c"]}
    inputs = [Path(__file__), headers / "proto/inference.h", headers / "libraries/inference.h",
              *(apps / name for name in ("voice-worker.h", "voice-client.h", "voice-dialogue.c",
                                         "voice-client.c", "voice-worker.c", "voice-sessions.h",
                                         "voice-sessions.c", "voice-playback.h", "voice-playback.c", "voice-segmenter.h", "voice-segmenter.c",
                                         "voice-audio.h", "voice-audio-client.h", "voice-audio-client.c",
                                         "voice-wake.h", "voice-wake.c")),
              ROOT / "src/voice/mfcc.c", ROOT / "src/voice/mfcc.h"]
    key = fingerprint(inputs, [sdk_key])[:20]
    stage = keyed(BUILD / "work" / f"voice-dialogue-{key}") / "stage"
    for name, sources in programs.items():
        binary = stage / "C" / name
        if not binary.exists():
            binary.parent.mkdir(parents=True, exist_ok=True)
            temporary = binary.with_suffix(".new")
            run(f"{prefix}-gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
                "-I", headers, "-I", apps, "-I", ROOT / "src/voice", *(apps / source for source in sources),
                "-lm", "-o", temporary)
            temporary.replace(binary)
    stt = ROOT / "tests/voice/jvscribe_library.c"
    stt_key = fingerprint([stt, headers / "proto/inference.h", headers / "libraries/inference.h"],
                          [sdk_key])[:20]
    helper_stage = keyed(BUILD / "work" / f"dialogue-stt-{stt_key}") / "stage"
    helper = helper_stage / "C/jvscribe-library"
    if not helper.exists():
        helper.parent.mkdir(parents=True, exist_ok=True)
        temporary = helper.with_suffix(".new")
        run(f"{prefix}-gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-I", headers, stt, "-o", temporary)
        temporary.replace(helper)
    publish(helper_stage, "dialogue-stt")

    publish(stage, "voice-dialogue")


def build_piper_text():
    _, prefix, sdk_key = validate_pair(Path(os.environ["AROS_SDK"]).expanduser())
    source = ROOT / "apps/piper-pcm.c"
    headers = BUILD / "hosted-x86_64/tts/Developer/include"
    inputs = [Path(__file__), source, headers / "proto/inference.h",
              headers / "libraries/inference.h"]
    key = fingerprint(inputs, [sdk_key])[:20]
    stage = keyed(BUILD / "work" / f"piper-text-{key}") / "stage"
    binary = stage / "C/piper-pcm"
    if not binary.exists():
        binary.parent.mkdir(parents=True, exist_ok=True)
        temporary = binary.with_suffix(".new")
        run(f"{prefix}-gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-I", headers, source, "-o", temporary)
        temporary.replace(binary)
    publish(stage, "piper-text")


def build(profile):
    tools = ["cc", "make", "cmake", "ninja", "curl", "tar", "patch", "sha256sum"]
    if profile in ORT_PROFILES or profile in ("webrtc", "jvscribe-frontend"):
        tools.append("unzip")
    if profile == "webrtc":
        tools.append("pkg-config")
    for tool in tools:
        if shutil.which(tool) is None:
            raise ValueError(f"Missing host tool: {tool}")
    jobs = int(os.environ["BUILD_JOBS"])
    if jobs < 1:
        raise ValueError("BUILD_JOBS must be positive")
    dev, prefix, sdk_key = validate_pair(Path(os.environ["AROS_SDK"]).expanduser())
    env = dict(os.environ)
    for name in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "LIBRARY_PATH",
                 "GCC_EXEC_PREFIX", "COMPILER_PATH", "CC", "CXX", "CFLAGS", "CXXFLAGS",
                 "INFERENCE_LLAMA_SOURCE", "INFERENCE_LLAMA_BUILD", "INFERENCE_ORT_LINK", "PYTHONPATH"):
        env.pop(name, None)
    settings = tuple(os.environ.get(name) or "0" for name in
                     ("INFERENCE_TEST_ALLOCATIONS", "INFERENCE_TRACE_REQUESTS"))
    if any(setting not in {"0", "1"} for setting in settings):
        raise ValueError("Instrumentation flags must be 0 or 1")
    simd = os.environ.get("INFERENCE_LLAMA_SIMD") or "off"
    if simd not in {"off", "avx2"}:
        raise ValueError("INFERENCE_LLAMA_SIMD must be off or avx2")
    # The scalar default keeps the existing cache keys.
    variant = [] if simd == "off" or profile not in ("language", "dialogue") else [simd]
    if profile in INPUTS:
        key = fingerprint([Path(__file__), SUPPORT / "experiments.py", ROOT / "ports/sources.tsv",
                           ROOT / "ports/acquire.py", ROOT / "ports/prepare.py", *INPUTS[profile]],
                          [sdk_key, profile])[:20]
        work = keyed(BUILD / "work" / f"{profile}-{key}")
        cache = BUILD / "downloads"
        stage = work / "stage"
        complete = work / ".complete"
        if complete.exists() and all(
                (stage / "C" / name).is_file() for name in json.loads(complete.read_text())):
            print(f"Up to date: hosted-x86_64 {profile}", flush=True)
        else:
            ort_work = work
            if profile in ORT_PROFILES:
                # Both builds use the same CPU runtime. Use its incremental CMake cache,
                # leaving the complete binaries for each operator set in separate stages.
                ort_key = fingerprint([*ORT_INPUTS, ROOT / "ports/sources.tsv"], [sdk_key])[:20]
                ort_work = keyed(BUILD / "work" / f"ort-runtime-{ort_key}")
            stage = build_port(profile, work, cache, prefix, dev, jobs, env, ort_work=ort_work)
            complete.write_text(json.dumps(sorted(p.name for p in (stage / "C").iterdir())))
        publish(stage, profile)
        return
    inputs = sorted((ROOT / "ports").glob("*.py")) + [ROOT / "ports/sources.tsv",
              ROOT / "tests/e4/aros-static.patch", Path(__file__), SUPPORT / "build-llama.sh"]
    ports = keyed(BUILD / "work" / fingerprint(inputs, [sdk_key, *variant])[:20])
    cache = BUILD / "downloads"

    def source(name):
        return prepare(cache, name, ports / "source" / name)

    aros = source("aros")
    gcc = source("gcc")
    ncnn = source("ncnn")
    generator = ports / "genmodule"
    if not generator.is_file():
        temporary = generator.with_suffix(".tmp")
        run("make", "-C", aros / "tools/genmodule", f"GENMODULE={temporary}",
            f"SRCDIR={aros}", "GENINCDIR=.", "HOST_CC=cc", "HOST_CFLAGS=-O2", env=env)
        temporary.replace(generator)

    backend = ports / "ncnn"
    ncnn_archive = backend / "src/libncnn.a"
    if not ncnn_archive.is_file():
        build_ncnn(ncnn, backend, prefix, jobs, env)
    archives = [ncnn_archive]
    if profile in ("stt", "tts", "dialogue"):
        ort_profile = {"stt": "jvscribe-ort", "tts": "piper-ort", "dialogue": "dialogue-ort"}[profile]
        ort_link = BUILD / f"hosted-x86_64/{ort_profile}/ort-link"
        if not (ort_link / "link.rsp").is_file():
            raise ValueError("Build the selected ORT Make prerequisite")
        env["INFERENCE_ORT_LINK"] = str(ort_link)
        archives.extend(sorted(ort_link.glob("*.a")))
        archives.extend((ort_link / "link.rsp", ort_link / "onnxruntime_c_api.h"))
    if profile in ("language", "dialogue"):
        llama = source("llama")
        llama_build = ports / "llama"
        if not (llama_build / "runtime-probe").is_file():
            run("sh", SUPPORT / "build-llama.sh", llama, llama_build, prefix, env=env)
        env.update(INFERENCE_LLAMA_SOURCE=str(llama), INFERENCE_LLAMA_BUILD=str(llama_build))
        archives.extend(llama_build / name for name in
                        ("src/libllama.a", "ggml/src/libggml.a",
                         "ggml/src/libggml-cpu.a", "ggml/src/libggml-base.a"))

    project = [p for folder in ("src", "include", "examples")
               for p in (ROOT / folder).rglob("*") if p.is_file()]
    key = fingerprint(project + archives + [SUPPORT / "link-hosted.sh", generator],
                      [profile, sdk_key, *settings, *variant])[:20]
    target = keyed(ports / f"{profile}-{key}")
    complete = target / ".complete"
    stage = target / "stage"
    required = [stage / name for name in ("Libs/inference.library", "C/inferencetest",
                                          "C/snntest", "Developer/include/proto/inference.h",
                                          "Developer/include/libraries/inference.h")]
    if profile == "language":
        required.append(stage / "C/e4runtime")
    if not complete.exists() or not all(p.is_file() for p in required):
        if target.exists():
            shutil.rmtree(target)
        target.mkdir()
        run("sh", SUPPORT / "link-hosted.sh", prefix, dev, generator, gcc,
            ncnn, backend, target, env=env)
        if profile == "language":
            shutil.copy2(llama_build / "runtime-probe", stage / "C/e4runtime")
        for artifact in required:
            if not artifact.is_file():
                raise ValueError(f"Missing build output: {artifact}")
        complete.touch()
    else:
        print(f"Up to date: hosted-x86_64 {profile}", flush=True)
    publish(stage, profile + ("-alloc" if settings[0] == "1" else "") +
            ("-trace" if settings[1] == "1" else "") + "".join(f"-{v}" for v in variant))


def publish(stage, name):
    output = BUILD / "hosted-x86_64"
    output.mkdir(exist_ok=True)
    link = output / name
    temporary = link.with_suffix(".new")
    temporary.unlink(missing_ok=True)
    temporary.symlink_to(os.path.relpath(stage, output), target_is_directory=True)
    temporary.replace(link)
    print(f"Artifacts: {link}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=[*PROFILES, "hosted-x86_64-voice-dialogue", "hosted-x86_64-piper-text", "clean", "distclean"])
    args = parser.parse_args()
    try:
        with (ROOT / ".inference-build.lock").open("a") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            if args.target == "distclean":
                if BUILD.exists():
                    shutil.rmtree(BUILD)
            elif args.target == "clean":
                for path in (BUILD / "work", BUILD / "hosted-x86_64"):
                    if path.exists():
                        shutil.rmtree(path)
            elif args.target == "hosted-x86_64-voice-dialogue":
                build_voice_dialogue()
            elif args.target == "hosted-x86_64-piper-text":
                build_piper_text()
            else:
                build(PROFILES[args.target])
            if args.target not in ("clean", "distclean"):
                try:
                    collect()
                except OSError as error:
                    print(f"Collection of superseded builds failed: {error}", file=sys.stderr, flush=True)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Build failed: {error}\n")


if __name__ == "__main__":
    main()
