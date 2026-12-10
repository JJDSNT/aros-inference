"""Build the previously demonstrated standalone hosted port controls."""
import os
import shutil
import subprocess
import sys
from pathlib import Path

from acquire import acquire
from prepare import prepare

SUPPORT = Path(__file__).resolve().parent
ROOT = SUPPORT.parent
VOICE = ROOT / "tests/voice"
ORT = ROOT / "ports/onnxruntime"

INPUTS = {
    "onnxruntime": [*ORT.glob("*.py"), *ORT.glob("*.patch"), *ORT.glob("*.cmake"),
                    ORT / "sources.tsv", *ORT.glob("*.config"),
                    VOICE / "ort_platform_probe.c", VOICE / "ort_platform_cpp_probe.cpp",
                    VOICE / "ort_port_probe.c", VOICE / "ort_bound_run.c", VOICE / "ort_bound_run.h"],
    "webrtc": [SUPPORT / "build-webrtc.sh", *(VOICE / "ports").glob("*.patch"),
               VOICE / "aec3_engine.cpp", VOICE / "aec3_engine.h", VOICE / "aec_native.c",
               VOICE / "webrtc_vad_host.c", VOICE / "ahi_pcm_input.c", VOICE / "ahi_pcm_input.h",
               *(ROOT / "src/voice").glob("*.h"), ROOT / "src/voice/endpoint.c"],
    "speexdsp": [SUPPORT / "build-speexdsp.py", VOICE / "aec_native.c",
                 *(ROOT / "src/voice").glob("*.h"), ROOT / "src/voice/speex_aec.c"],
    "jvscribe-frontend": [VOICE / "stt_fbank.cpp"],
}


def run(*args, **options):
    subprocess.run(args, check=True, **options)


def build_port(name, work, cache, prefix, dev, jobs, env):
    stage = work / "stage"
    clients = stage / "C"
    clients.mkdir(parents=True, exist_ok=True)
    if name == "onnxruntime":
        wheel = acquire(cache, "flatbuffers-python")
        archives = work / "archives"
        if not archives.exists():
            shared = cache / "onnxruntime"
            shared.mkdir(exist_ok=True)
            archives.symlink_to(shared, target_is_directory=True)
        run(sys.executable, ORT / "build.py", "aros", "--work", work, "--jobs", str(jobs),
            "--cc", f"{prefix}-gcc", "--cxx", f"{prefix}-g++", "--sdk", dev,
            env=dict(env, PYTHONPATH=str(wheel)))
        shutil.copy2(work / "aros/MinSizeRel/ort-native-probe", clients)
        for probe in ("ort-platform", "ort-platform-cpp"):
            shutil.copy2(work / "aros" / probe, clients)
    elif name == "webrtc":
        wheel = acquire(cache, "meson")
        host = work / "host"
        host.mkdir(exist_ok=True)
        run("unzip", "-oq", wheel, "-d", host)
        bindir = host / "bin"
        bindir.mkdir(exist_ok=True)
        meson = bindir / "meson"
        meson.write_text(f"#!{sys.executable}\nfrom mesonbuild.mesonmain import main\nmain()\n")
        meson.chmod(0o755)
        archives = [acquire(cache, item) for item in ("abseil", "webrtc")]
        path = os.pathsep.join((str(bindir), env.get("PATH", os.defpath)))
        run("sh", SUPPORT / "build-webrtc.sh", prefix, dev, work, *archives,
            env=dict(env, PATH=path,
                     PYTHONPATH=str(host), VOICE_BUILD_JOBS=str(jobs)))
        for probe in ("aec-aec3", "webrtc-vad"):
            shutil.copy2(work / probe, clients)
    elif name == "speexdsp":
        run(sys.executable, SUPPORT / "build-speexdsp.py", cache, dev.parent.parent,
            work, "--jobs", str(jobs), env=env)
        for variant in ("float", "fixed"):
            shutil.copy2(work / f"aec-speex-{variant}", clients)
    elif name == "jvscribe-frontend":
        kaldi = prepare(cache, "kaldi-fbank", work / "kaldi-fbank")
        kiss = prepare(cache, "kissfft", work / "kissfft")
        flags = ["-O2", "-Wa,-mrelax-relocations=no", "-I", kiss]
        objects = []
        for source in ("kiss_fft", "kiss_fftr"):
            obj = work / f"{source}.o"
            run(f"{prefix}-gcc", *flags, "-c", kiss / f"{source}.c", "-o", obj, env=env)
            objects.append(obj)
        modules = ("feature-fbank feature-functions feature-mfcc feature-raw-audio-samples "
                   "feature-window istft kaldi-math mel-computations online-feature rfft stft "
                   "whisper-feature").split()
        run(f"{prefix}-g++", "-std=c++17", *flags, "-I", kaldi, VOICE / "stt_fbank.cpp",
            *(kaldi / "kaldi-native-fbank/csrc" / f"{module}.cc" for module in modules),
            *objects, "-o", clients / "stt-fbank", env=env)
    return stage
