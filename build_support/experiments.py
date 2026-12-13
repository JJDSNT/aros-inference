"""Build the previously demonstrated standalone hosted port controls."""
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

from acquire import acquire
from prepare import prepare
from phonemizer import INPUTS as PHONEMIZER_INPUTS, build_phonemizer

SUPPORT = Path(__file__).resolve().parent
ROOT = SUPPORT.parent
VOICE = ROOT / "tests/voice"
ORT = ROOT / "ports/onnxruntime"

ORT_INPUTS = [*ORT.glob("*.py"), *ORT.glob("*.patch"), *ORT.glob("*.cmake"), ORT / "sources.tsv"]
ORT_BINDING = [base / name for base in (VOICE, ROOT / "src/ort")
               for name in ("ort_bound_run.c", "ort_bound_run.h")]

ORT_PROFILES = {"onnxruntime": "control", "jvscribe-ort": "jvscribe", "piper-ort": "piper", "dialogue-ort": "dialogue"}

INPUTS = {
    "piper-phonemizer": PHONEMIZER_INPUTS,
    "onnxruntime": [*ORT_INPUTS, *ORT_BINDING, ORT / "dynamic-int64.required_operators_and_types.config",
                    VOICE / "ort_platform_probe.c", VOICE / "ort_platform_cpp_probe.cpp",
                    VOICE / "ort_port_probe.c"],
    "jvscribe-ort": [*ORT_INPUTS, *ORT_BINDING, ORT / "jvscribe.config", VOICE / "jvscribe_ort_probe.c"],
    "dialogue-ort": [*ORT_INPUTS, *ORT_BINDING, ORT / "dialogue.config", VOICE / "ort_port_probe.c"],
    "piper-ort": [*ORT_INPUTS, *ORT_BINDING, ORT / "piper.config", VOICE / "ort_port_probe.c"],
    "webrtc": [ROOT / "apps/dialogue-capture.c", ROOT / "apps/voice-audio.c", ROOT / "apps/voice-audio.h",
               ROOT / "apps/voice-playback.c", ROOT / "apps/voice-playback.h", SUPPORT / "build-webrtc.sh", *(VOICE / "ports").glob("*.patch"),
               VOICE / "aec3_engine.cpp", VOICE / "aec3_engine.h", VOICE / "aec_native.c",
               VOICE / "webrtc_vad_host.c", VOICE / "ahi_pcm_input.c", VOICE / "ahi_pcm_input.h",
               *(ROOT / "src/voice").glob("*.h"), ROOT / "src/voice/endpoint.c"],
    "speexdsp": [SUPPORT / "build-speexdsp.py", VOICE / "full_duplex_native.c",
                 VOICE / "ahi_pcm_input.c", VOICE / "ahi_pcm_input.h",
                 ROOT / "src/voice/energy_vad.c", ROOT / "src/voice/energy_vad.h",
                 ROOT / "src/voice/endpoint.c", ROOT / "src/voice/endpoint.h", VOICE / "aec_native.c",
                 *(ROOT / "src/voice").glob("*.h"), ROOT / "src/voice/speex_aec.c"],
    "jvscribe-frontend": [VOICE / "stt_fbank.cpp"],
}


def run(*args, **options):
    subprocess.run(args, check=True, **options)


def stage_ort_link(ort_work, stage):
    """Export the archives used by the pinned CMake CPU probe."""
    config = ort_work / "aros/MinSizeRel"
    commands = subprocess.check_output(
        ["ninja", "-t", "commands", "ort-native-probe"], cwd=config, text=True)
    link = shlex.split(commands.splitlines()[-1])
    if "ort-native-probe" not in link or "-Wl,--start-group" not in link:
        raise ValueError("Unexpected ORT link command")
    destination = stage / "ort-link"
    destination.mkdir(exist_ok=True)
    archives = list(dict.fromkeys(token for token in link if token.endswith(".a")))
    if "libonnxruntime_session.a" not in archives:
        raise ValueError("ORT session archive is missing")
    response = ["-Wl,--start-group"]
    for number, filename in enumerate(archives):
        archive = destination / f"{number:02d}-{Path(filename).name}"
        shutil.copy2(config / filename, archive)
        response.append(shlex.quote(str(archive)))
    response += ["-lpthread", "-Wl,--end-group"]
    (destination / "link.rsp").write_text("\n".join(response) + "\n")
    include = ort_work / "aros/source/onnxruntime/include/onnxruntime/core/session"
    shutil.copy2(include / "onnxruntime_c_api.h", destination)


def build_port(name, work, cache, prefix, dev, jobs, env, *, ort_work):
    stage = work / "stage"
    clients = stage / "C"
    clients.mkdir(parents=True, exist_ok=True)
    if name in ORT_PROFILES:
        wheel = acquire(cache, "flatbuffers-python")
        ort_work.mkdir(parents=True, exist_ok=True)
        archives = ort_work / "archives"
        if not archives.exists():
            shared = cache / "onnxruntime"
            shared.mkdir(exist_ok=True)
            archives.symlink_to(shared, target_is_directory=True)
        profile = ORT_PROFILES[name]
        run(sys.executable, ORT / "build.py", "aros", "--work", ort_work, "--jobs", str(jobs),
            "--profile", profile, "--cc", f"{prefix}-gcc", "--cxx", f"{prefix}-g++", "--sdk", dev,
            env=dict(env, PYTHONPATH=str(wheel)))
        shutil.copy2(ort_work / "aros/MinSizeRel/ort-native-probe", clients)
        if profile != "control":
            stage_ort_link(ort_work, stage)
        if profile == "control":
            for probe in ("ort-platform", "ort-platform-cpp"):
                shutil.copy2(ort_work / "aros" / probe, clients)
    elif name == "piper-phonemizer":
        build_phonemizer(work, cache, prefix, jobs, env)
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
        for probe in ("aec-aec3", "webrtc-vad", "dialogue-capture", "voice-audio"):
            shutil.copy2(work / probe, clients)
    elif name == "speexdsp":
        run(sys.executable, SUPPORT / "build-speexdsp.py", cache, dev.parent.parent,
            work, "--jobs", str(jobs), env=env)
        for variant in ("float", "fixed"):
            for probe in ("aec", "duplex"):
                shutil.copy2(work / f"{probe}-speex-{variant}", clients)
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
            *objects,
            # AROS executables are relocatable ELF. Each inline C++ function
            # otherwise keeps its own COMDAT group section, and LoadSeg
            # allocated and relocated 10,509 of them: 0.7 s per start. Merged
            # into ordinary sections: 856 sections, 0.01 s, identical output.
            "-Wl,--force-group-allocation",
            "-o", clients / "stt-fbank", env=env)
    return stage
