#!/usr/bin/env python3
"""Run bounded native smoke regressions using artifacts staged by Make."""
import argparse
import array
import base64
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import hashlib
import math
import os
import re
import runpy
import shutil
import tarfile
import struct
import subprocess
import sys
import time
from pathlib import Path
from tempfile import mkdtemp

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ports"))
from acquire import acquire

BUILD = ROOT / ".inference-build"
FIXTURE_LOCK = ROOT / "tests/hosted-fixtures.tsv"
ORT = ROOT / "ports/onnxruntime"


def run(*args, **options):
    subprocess.run(args, check=True, **options)


def require_log(path, marker):
    output = path.read_text()
    print(output.strip(), flush=True)
    if marker not in output:
        raise ValueError(f"Missing {marker!r} in {path}")


def fixture(cache, name):
    return acquire(cache, name, FIXTURE_LOCK)


# Stages built with INFERENCE_LLAMA_SIMD=avx2 are published with this suffix.
LLAMA_VARIANT = "-avx2" if os.environ.get("INFERENCE_LLAMA_SIMD") == "avx2" else ""

# Dialogue model fixture and guest memory in MiB for the text and spoken
# checks. The guests are near the measured minimum for each model. The
# scalar build keeps all weights in one buffer and needs a larger
# contiguous block for the 1.5B model.
DIALOGUE_MODELS = {"qwen-ptbr": (768, 1024),
                   "qwen15-ptbr": (1536, 2048) if LLAMA_VARIANT else (2048, 2048)}
DIALOGUE_MODEL = os.environ.get("INFERENCE_DIALOGUE_MODEL") or "qwen-ptbr"

def boot(guest, out, commands, timeout=35, stack=1048576, xvfb=False, log="boot.log", extra_env=None):
    environment = dict(os.environ if extra_env is None else extra_env)
    environment.pop("DISPLAY", None)
    launcher = ("xvfb-run", "-a") if xvfb else ()
    run(*launcher, sys.executable, ROOT / "tests/e3/run_hosted.py", "--timeout", str(timeout), guest,
        out / log, "FailAt 21", f"Stack {stack}", *commands, env=environment)


def make_guest(image, out):
    guest = out / "guest"
    run("cp", "-a", "--reflink=auto", image, guest)
    # The reference image's kernel is used as is. AROS_TEST_KERNEL replaces it
    # only to test another kernel build (the XSAVE fix of AROS PR #2659 is in
    # the reference pair since 2026-12-13).
    if kernel := os.environ.get("AROS_TEST_KERNEL"):
        shutil.copy2(kernel, guest / "boot/linux/kernel")
        print(f"Guest kernel SHA-256: {hashlib.sha256((guest / 'boot/linux/kernel').read_bytes()).hexdigest()}",
              flush=True)
    return guest


def core(image, stage, out, cache):
    model = fixture(cache, "mnist")
    uv = shutil.which("uv")
    if uv is None:
        raise ValueError("Install uv to prepare the pinned CPython 3.11 MNIST conversion environment")
    environment = out / "venv"
    base_lock = ORT / "fixture-requirements.txt"
    lock = out / "mnist-requirements.txt"
    lock.write_text("\n".join(line for line in base_lock.read_text().splitlines()
                              if line.startswith(("numpy==", "onnx==", "protobuf=="))) + "\n")
    uv_env = dict(os.environ, UV_CACHE_DIR=str(cache / "uv"))
    run(uv, "venv", "--python", "3.11", environment, env=uv_env)
    python = environment / "bin/python"
    run(uv, "pip", "install", "--python", python, "--require-hashes", "--only-binary", ":all:",
        "-r", lock, env=uv_env)
    run(python, ROOT / "AI_context/research/evidence/e1-probe/convert.py", model, out)
    verify = ROOT / "scripts/verify-e1.py"
    run(sys.executable, verify, image, stage, out / "mnist.bin", out / "mnist")
    snn = out / "snn.lif"
    run(sys.executable, ROOT / "tests/e2/make_model.py", snn)
    guest = out / "guest"
    run(sys.executable, verify, image, stage, out / "mnist.bin", out / "snn",
        "--snn-only", "--snn-model", snn, "--guest-dir", guest)
    compile_client(image, stage, ROOT / "tests/e3/async_backends.c", guest / "C/e3async")
    boot(guest, out, ["C:e3async >SYS:e3-async.log"])
    require_log(guest / "e3-async.log", "E3 ASYNC BACKENDS PASS")


def compile_client(image, stage, source, output, *flags):
    compiler = image.parent / "bin/x86_64-aros-gcc"
    run(compiler, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
        "-I", stage / "Developer/include", source, "-o", output)


def language(image, stage, out, cache):
    guest = make_guest(image, out)
    shutil.copy2(stage / "Libs/inference.library", guest / "Libs")
    shutil.copy2(fixture(cache, "smollm"), guest)
    (guest / "e4-bad.gguf").write_text("garbage")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + "\nmemory 320\n")
    compile_client(image, stage, ROOT / "tests/e4/integration-client.c", guest / "C/e4integration",
                   *(["-DE4_LLAMA_AVX2"] if LLAMA_VARIANT else []))
    boot(guest, out, ["C:e4integration >SYS:e4.log"], timeout=90)
    require_log(guest / "e4.log", "E4 INTEGRATION PASS")


def language_admission(image, stage, out, cache):
    """Memory admission through the library vectors, near each boundary."""
    small, medium, large = (fixture(cache, name) for name in ("smollm", "qwen-ptbr", "qwen15-ptbr"))
    # (name, model, guest MiB, model result, session result, fragment MiB)
    cases = [("session-refused", small, 192, "ok", "nomem", None),
             ("model-refused", large, 768, "nomem", "ok", None),
             ("fragmented-then-admitted", medium, 2048, "ok", "ok", 200),
             ("large-admitted", large, 2048, "ok", "ok", None)]
    if LLAMA_VARIANT:
        # Split weight buffers fit where the free blocks are smaller than the weights.
        cases.append(("split-buffers-session-refused", large, 1250, "ok", "nomem", None))
    else:
        # The single scalar weight buffer needs one block for all tensors.
        cases.append(("contiguous-model-refused", large, 1536, "nomem", "ok", None))
    for name, model, memory, model_result, session_result, hole in cases:
        case = out / name
        case.mkdir()
        guest = make_guest(image, case)
        shutil.copy2(stage / "Libs/inference.library", guest / "Libs")
        compile_client(image, stage, ROOT / "tests/e4/admission-client.c", guest / "C/e4admit")
        run(sys.executable, ROOT / "tests/e4/make-incompatible-gguf.py", guest / "e4-q4-2.gguf")
        shutil.copy2(model, guest / "model.gguf")
        config = guest / "boot/linux/AROSBootstrap.conf"
        config.write_text(config.read_text() + f"\nmemory {memory}\n")
        arguments = f"SYS:model.gguf {model_result} {session_result}" + (f" {hole}" if hole else "")
        boot(guest, case, [f"C:e4admit {arguments} >SYS:admit.log"], timeout=600)
        require_log(guest / "admit.log", "E4 ADMISSION PASS")
        print(f"admission {name}: pass", flush=True)

def model_query(image, stage, out, cache):
    """Model query (ADR 0002 feasibility query) on the llama.cpp and ORT backends."""
    model, config = (fixture(cache, name) for name in ("piper-faber-model", "piper-faber-config"))
    python = voice_reference(out, cache)
    run(python, ROOT / "tests/voice/piper_fixture.py", "prepare", model, config, out)
    guest = make_guest(image, out)
    shutil.copy2(stage / "Libs/inference.library", guest / "Libs")
    compile_client(image, stage, ROOT / "tests/e4/query-client.c", guest / "C/e4query")
    shutil.copy2(fixture(cache, "smollm"), guest / "e4-model.gguf")
    run(sys.executable, ROOT / "tests/e4/make-architecture-gguf.py", "gpt2", guest / "e4-gpt2.gguf")
    (guest / "e4-garbage").write_bytes(b"garbage, neither GGUF nor ORT")
    shutil.copy2(out / f"{model.stem}.basic.ort", guest / "faber.ort")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + "\nmemory 512\n")
    boot(guest, out, ["C:e4query SYS:e4-model.gguf SYS:e4-gpt2.gguf SYS:e4-garbage SYS:faber.ort "
                      ">SYS:query.log"], timeout=180)
    require_log(guest / "query.log", "E4 QUERY PASS")


def language_reuse(image, stage, out, cache):
    """KV prefix reuse equals a fresh Session, including after cancellation."""
    guest = make_guest(image, out)
    shutil.copy2(stage / "Libs/inference.library", guest / "Libs")
    compile_client(image, stage, ROOT / "tests/e4/reuse-client.c", guest / "C/e4reuse")
    shutil.copy2(fixture(cache, "smollm"), guest / "e4-model.gguf")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + "\nmemory 320\n")
    boot(guest, out, ["C:e4reuse SYS:e4-model.gguf >SYS:reuse.log"], timeout=300)
    print((guest / "reuse.log").read_text(), end="", flush=True)
    require_log(guest / "reuse.log", "E4 REUSE PASS")

def voice_dialogue(image, stage, out, cache):
    guest = make_guest(image, out)
    language_stage = stage.parent / f"language{LLAMA_VARIANT}"
    shutil.copy2(language_stage / "Libs/inference.library", guest / "Libs")
    for program in ("voice-dialogue", "voice-worker"):
        shutil.copy2(stage / "C" / program, guest / "C")
    shutil.copy2(fixture(cache, "smollm"), guest)
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + "\nmemory 320\n")
    (guest / "dialogue.txt").write_text(
        "Meu nome é Ana.\nQual é o meu nome?\n/reset\nQual é o meu nome?\n/quit\n",
        encoding="utf-8")
    boot(guest, out, ["C:voice-dialogue <SYS:dialogue.txt >SYS:dialogue.log SYS:e4-model.gguf"],
         timeout=90)
    trace = guest / "dialogue.log"
    require_log(trace, "dialogue_closed=pass")
    lines = trace.read_text().splitlines()
    replies = [line.removeprefix("reply=") for line in lines if line.startswith("reply=")]
    history = [line for line in lines if line.startswith("history_turns=")]
    if (history != ["history_turns=0", "history_turns=1", "history_turns=0"] or
            "history=reset" not in lines or len(replies) != 3 or replies[1] == replies[2]):
        raise ValueError("Native dialogue failed the context/reset control")


def voice_dialogue_ptbr(image, stage, out, cache, *, spoken=False, live=False, automatic=False):
    guest = make_guest(image, out)
    profile = "dialogue" if spoken else "language"
    shutil.copy2(stage.parent / f"{profile}{LLAMA_VARIANT}" / "Libs/inference.library", guest / "Libs")
    for program in ("voice-dialogue", "voice-worker"):
        shutil.copy2(stage / "C" / program, guest / "C")
    if DIALOGUE_MODEL not in DIALOGUE_MODELS:
        raise ValueError(f"INFERENCE_DIALOGUE_MODEL must be one of {sorted(DIALOGUE_MODELS)}")
    print(f"Dialogue model: {DIALOGUE_MODEL}", flush=True)
    shutil.copy2(fixture(cache, DIALOGUE_MODEL), guest / "dialogue.gguf")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + f"\nmemory {DIALOGUE_MODELS[DIALOGUE_MODEL][spoken]}\n")
    (guest / "dialogue.txt").write_text(
        "Meu nome é Helena e moro em Recife. Cumprimente-me pelo nome.\n"
        "Qual é o meu nome e em que cidade moro?\n/reset\n/quit\n", encoding="utf-8")
    if live:
        (guest / "dialogue.txt").write_text("/replay-silence\n/replay-stt-fail\n/listen\n/listen\n/reset\n/quit\n")
    mode = "--listen 2" if automatic else "--speak" if spoken else "--chatml"
    commands = [f"C:voice-dialogue <SYS:dialogue.txt >SYS:dialogue.log SYS:dialogue.gguf {mode}"]
    if spoken:
        spoken_run(guest, stage, out, cache, commands, live=live)
    else:
        boot(guest, out, commands, timeout=350 if DIALOGUE_MODEL == "qwen-ptbr" else 900, xvfb=True)
    trace = guest / "dialogue.log"
    require_log(trace, "dialogue_closed=pass")
    lines = trace.read_text().splitlines()
    replies = [line.removeprefix("reply=").casefold() for line in lines if line.startswith("reply=")]
    history = [line for line in lines if line.startswith("history_turns=")]
    completion = "spoken_turn_limit=complete" if automatic else "history=reset"
    if len(replies) != 2 or history != ["history_turns=0", "history_turns=1"] or completion not in lines:
        raise ValueError("Portuguese dialogue failed two-turn history or completion")
    recall = ("helena" in replies[0] and "helena" in replies[1] and "recife" in replies[1] and
              any(word in replies[1] for word in ("você", "seu", "sua")))
    if live:
        recall = ("helena" in replies[0] and "helena" in replies[1] and "recife" in replies[1])
    if spoken:
        print(f"spoken_semantic_recall={'pass' if recall else 'miss'}")
    if live:
        validate_live_dialogue(trace, automatic=automatic)
    elif not recall:
        raise ValueError("Portuguese dialogue failed greeting, recall or role adherence")


def stage_ahi(guest):
    # The reference image carries the ALSA driver of AROS PR #2620; the
    # settings replace it only to test other builds.
    for setting, destination in (("AROS_TEST_AHI_DEVICE", "Devs/ahi.device"),
                                 ("AROS_TEST_AHI_DRIVER", "Devs/AHI/alsa.audio")):
        source = os.environ.get(setting)
        if source:
            shutil.copy2(source, guest / destination)
        digest = hashlib.sha256((guest / destination).read_bytes()).hexdigest()
        print(f"{destination} SHA-256: {digest}", flush=True)


def spoken_run(guest, stage, out, cache, commands, *, live, feed=None, before_boot=None, capture=None,
               during=None):
    feed = live if feed is None else feed
    stage_ahi(guest)
    phonemizer = stage.parent / "piper-phonemizer"
    shutil.copytree(phonemizer / "Voice", guest / "Voice")
    shutil.copy2(phonemizer / "C/piper-phonemize", guest / "C")
    shutil.copy2(stage.parent / "piper-text/C/piper-pcm", guest / "C")
    model, config = (fixture(cache, name) for name in ("piper-faber-model", "piper-faber-config"))
    python = voice_reference(out, cache)
    run(python, ROOT / "tests/voice/piper_text.py", "package", model, config, out)
    shutil.copy2(out / f"{model.stem}.basic.ort", guest / "Voice/faber.ort")
    shutil.copy2(out / "faber.map", guest / "Voice")
    if live:
        jvscribe, tokens = (fixture(cache, name) for name in ("jvscribe", "jvscribe-tokens"))
        run(python, ROOT / "tests/voice/dialogue_input.py", jvscribe, model, config, out)
        shutil.copy2(out / f"{jvscribe.stem}.basic.ort", guest / "Voice/jvscribe.ort")
        shutil.copy2(tokens, guest / "Voice/tokens.txt")
        for profile, binary in (("webrtc", "dialogue-capture"), ("webrtc", "voice-audio"),
                                ("jvscribe-frontend", "stt-fbank"), ("dialogue-stt", "jvscribe-library")):
            shutil.copy2(stage.parent / profile / "C" / binary, guest / "C")
        (guest / "silence.pcm").write_bytes(bytes(32000))
        shutil.copy2(out / "input-1.pcm", guest / "stt-fail.pcm")
    if before_boot:
        before_boot(python)
    sink = os.environ.get("AROS_TEST_PULSE_SINK", "RDPSink")
    if not sink or any(not (char.isalnum() or char in "_-.") for char in sink):
        raise ValueError("Invalid PulseAudio sink name")
    alsa = out / "asound.conf"
    alsa.write_text(f'</usr/share/alsa/alsa.conf>\npcm.!default {{ type pulse device "{sink}" }}\n'
                    'ctl.!default { type pulse }\n')
    if live:
        alsa.write_text(f'</usr/share/alsa/alsa.conf>\npcm.dialogue_in {{ type pulse device "{capture or sink + ".monitor"}" }}\n'
                        f'pcm.dialogue_out {{ type pulse device "{sink}" }}\n'
                        'pcm.!default { type asym capture.pcm "dialogue_in" playback.pcm "dialogue_out" }\n'
                        'ctl.!default { type pulse }\n')
    env = dict(os.environ, ALSA_CONFIG_PATH=str(alsa))
    with (out / "monitor.pcm").open("wb") as recording:
        recorder = subprocess.Popen(["parec", "--device", f"{sink}.monitor", "--raw",
                                     "--format=s16le", "--rate=22050", "--channels=1"], stdout=recording)
        try:
            if live and feed:
                with ThreadPoolExecutor(max_workers=1) as executor:
                    active = executor.submit(boot, guest, out, commands, timeout=650, xvfb=True, extra_env=env)
                    for number in (1, 2):
                        deadline = time.monotonic() + 310
                        trace = guest / "dialogue.log"
                        while not active.done() and time.monotonic() < deadline:
                            if trace.exists() and trace.read_text().count("ahi_capture_rate=16000 start=0") >= number:
                                # A person answers a moment after the reply ends; the
                                # capture re-arms at once since streamed playback.
                                time.sleep(3.0)
                                run("paplay", "--device", sink, out / f"input-{number}.wav")
                                break
                            time.sleep(.02)
                        else:
                            raise ValueError(f"Capture did not arm for controlled turn {number}")
                    active.result()
            elif during:
                with ThreadPoolExecutor(max_workers=1) as executor:
                    active = executor.submit(boot, guest, out, commands, timeout=900, xvfb=True, extra_env=env)
                    during(active)
                    active.result()
            else:
                boot(guest, out, commands, timeout=600, xvfb=True, extra_env=env)
            if recorder.poll() is not None:
                raise ValueError("Pulse monitor stopped during playback")
        finally:
            if recorder.poll() is None:
                recorder.terminate()
                recorder.wait(timeout=5)
    if not live:
        run(python, ROOT / "tests/voice/spoken_monitor.py", out)
    elif feed:
        run(python, ROOT / "tests/voice/dialogue_monitor.py", out)


def validate_live_dialogue(trace, *, automatic=False):
    text = trace.read_text()
    prelude, first, second = text.split("ahi_capture_rate=16000 start=0")
    if not automatic and ("turn=no_utterance" not in prelude or "turn=stt_rejected" not in prelude or
            "ahi_playback=" in prelude or "submitted_context_begin" in prelude):
        raise ValueError("Silence or STT failure control did not suppress playback")
    turns = []
    for part in (first, second):
        # The persistent audio process (voice-audio) reports each listen with
        # its block, gap and drop counts; the per-turn helper with ahi_stop.
        process = "voice_audio_listen=utterance" in part
        order = ["voice_audio_listen=utterance", "vad_endpoint="] if process else ["vad_endpoint=", "ahi_stop=0"]
        order += ["capture_closed=pass", "native_transcript=",
                  "submitted_context_begin", "reply=", "ahi_playback=0", "ahi_closed=pass"]
        offset = 0
        for marker in order:
            index = part.find(marker, offset)
            if index < 0:
                raise ValueError(f"Missing or out-of-order live turn marker: {marker}")
            offset = index + len(marker)
        turns.append(next(line.split("=", 1)[1] for line in part.splitlines()
                          if line.startswith("native_transcript=")))
        continuous = re.search(r" gaps=0 dropped=0 ", part) is not None if process else "after_stop=0" in part
        if not continuous or "capture_gap=discarded" in part:
            raise ValueError("Capture discontinuity in the controlled turn")
    # Live capture: the block alignment to the speech varies between runs and
    # JVscribe then spells the name "helena" or "heleena" (same samples).
    if (not re.search(r"hele+na", turns[0].casefold()) or "recife" not in turns[0].casefold()
            or "nome" not in turns[1].casefold()):
        raise ValueError(f"Unexpected recognition: {turns}")
    second_context = second.split("submitted_context_begin", 1)[1].split("submitted_context_end", 1)[0]
    first_reply = next(line.split("=", 1)[1] for line in first.splitlines() if line.startswith("reply="))
    if not all(item in second_context for item in (*turns, first_reply)):
        raise ValueError("Second context did not carry the prior exchange and current transcript")
    print("live_infrastructure=pass")


def worker_control(image, stage, out, cache):
    """Stop the voice worker in every stage, reset, release and restart it."""
    guest = make_guest(image, out)
    shutil.copy2(stage.parent / f"dialogue{LLAMA_VARIANT}/Libs/inference.library", guest / "Libs")
    for program in ("voice-dialogue", "voice-worker"):
        shutil.copy2(stage / "C" / program, guest / "C")
    if DIALOGUE_MODEL not in DIALOGUE_MODELS:
        raise ValueError(f"INFERENCE_DIALOGUE_MODEL must be one of {sorted(DIALOGUE_MODELS)}")
    shutil.copy2(fixture(cache, DIALOGUE_MODEL), guest / "dialogue.gguf")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + f"\nmemory {DIALOGUE_MODELS[DIALOGUE_MODEL][1]}\n")
    # The control client starts PROGDIR:voice-worker, so it lives beside it in C:.
    compile_client(image, stage.parent / "language", ROOT / "tests/voice/worker_control.c",
                   guest / "C/worker-control", "-I", ROOT / "apps", ROOT / "apps/voice-client.c")
    # spoken_run stages the first recorded utterance as SYS:stt-fail.pcm.
    commands = ["C:worker-control SYS:stt-fail.pcm >SYS:control.log"]
    spoken_run(guest, stage, out, cache, commands, live=True, feed=False)
    print((guest / "control.log").read_text(), end="", flush=True)
    require_log(guest / "control.log", "WORKER CONTROL PASS")

WAKE_DIR = Path(os.environ.get("VOICE_WAKE_DIR", ROOT / ".voice-work/inputs/fixed-graph"))


def handsfree(image, stage, out, cache):
    """Hands-free turns through the persistent audio process: a replayed wake
    word opens a replayed first turn, which is answered and spoken; a
    replayed other phrase does not wake; both leave the mode cleanly."""
    model = WAKE_DIR / "hey.ifg"
    if not model.is_file():
        raise ValueError(f"Missing {model}: reproduce the Tiny KWS IFG1 model as in tests/voice/README.md "
                         "or set VOICE_WAKE_DIR")
    guest = make_guest(image, out)
    shutil.copy2(stage.parent / f"dialogue{LLAMA_VARIANT}/Libs/inference.library", guest / "Libs")
    for program in ("voice-dialogue", "voice-worker"):
        shutil.copy2(stage / "C" / program, guest / "C")
    if DIALOGUE_MODEL not in DIALOGUE_MODELS:
        raise ValueError(f"INFERENCE_DIALOGUE_MODEL must be one of {sorted(DIALOGUE_MODELS)}")
    shutil.copy2(fixture(cache, DIALOGUE_MODEL), guest / "dialogue.gguf")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + f"\nmemory {DIALOGUE_MODELS[DIALOGUE_MODEL][1]}\n")
    (guest / "dialogue.txt").write_text("/handsfree SYS:hands-wake.pcm SYS:first.pcm\n"
                                        "/handsfree SYS:hands-other.pcm SYS:first.pcm\n/quit\n")
    commands = ["C:voice-dialogue <SYS:dialogue.txt >SYS:dialogue.log SYS:dialogue.gguf --speak"]

    def stage_inputs(python):
        shutil.copy2(model, guest / "Voice/wake.ifg")
        # The descriptor next to the model, from the pinned upstream metadata.
        archive = Path(os.environ.get("VOICE_WAKE_ARCHIVE", ROOT / ".voice-work/inputs/aros-tiny-kws.tar.gz"))
        with tarfile.open(archive) as source:
            member = next(m for m in source.getmembers()
                          if m.name.endswith("models/examples/hey_assistant/metadata.json"))
            (out / "hey-metadata.json").write_bytes(source.extractfile(member).read())
        run(python, ROOT / "tests/voice/wake_metadata.py", out / "hey-metadata.json", guest / "Voice/wake.json",
            "--phrase", "Hey assistant", "--language", "en", "--threshold", "0.8",
            "--source", "tiny-keyword-spotting a15fe434 example hey_assistant", "--license", "GPL-3.0 project; weights under review")
        for name in ("wake", "other"):
            run(python, ROOT / "tests/voice/wake_fixture.py", WAKE_DIR / f"hey-{name}.pcm",
                out / f"hands-{name}.pcm")
            shutil.copy2(out / f"hands-{name}.pcm", guest)
        shutil.copy2(out / "input-1.pcm", guest / "first.pcm")

    spoken_run(guest, stage, out, cache, commands, live=True, feed=False, before_boot=stage_inputs)
    trace = guest / "dialogue.log"
    text = trace.read_text(errors="replace")
    require_log(trace, "dialogue_closed=pass")
    expected = ["voice_audio=process", "wake_model=SYS:Voice/wake.ifg phrase=Hey assistant threshold=0.80",
                "wake_listening=1", "wake=detected",
                "handsfree_wake=1", "voice_audio_listen=utterance", "native_transcript=", "reply=",
                "ahi_playback=0", "handsfree_turn=0", "handsfree_wake=0", "handsfree_turn=", "voice_audio_closed=pass"]
    offset = 0
    for marker in expected:
        index = text.find(marker, offset)
        if index < 0:
            raise ValueError(f"Missing or out-of-order hands-free marker: {marker}")
        offset = index + len(marker)
    if text.count("wake=detected") != 1:
        raise ValueError("The other phrase woke the assistant")
    print("HANDSFREE PASS", flush=True)


def full_duplex(image, stage, out, cache):
    """Full duplex on a route without an acoustic echo path (as a headset):
    the guest captures from a virtual microphone (a PulseAudio null sink)
    and plays to the sink. Speech injected over the first reply interrupts
    it and becomes the next turn; the second reply, with nobody speaking,
    plays to the end (no self-interruption)."""
    guest = make_guest(image, out)
    shutil.copy2(stage.parent / f"dialogue{LLAMA_VARIANT}/Libs/inference.library", guest / "Libs")
    for program in ("voice-dialogue", "voice-worker"):
        shutil.copy2(stage / "C" / program, guest / "C")
    if DIALOGUE_MODEL not in DIALOGUE_MODELS:
        raise ValueError(f"INFERENCE_DIALOGUE_MODEL must be one of {sorted(DIALOGUE_MODELS)}")
    shutil.copy2(fixture(cache, DIALOGUE_MODEL), guest / "dialogue.gguf")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + f"\nmemory {DIALOGUE_MODELS[DIALOGUE_MODEL][1]}\n")
    (guest / "dialogue.txt").write_text(
        "Meu nome é Helena e moro em Recife. Conte uma história longa sobre a minha cidade.\n"
        "Diga uma frase curta sobre o mar.\n/quit\n", encoding="utf-8")
    commands = ["SetEnv VoiceDuplex full",
                "C:voice-dialogue <SYS:dialogue.txt >SYS:dialogue.log SYS:dialogue.gguf --speak"]
    microphone = "aros_virtual_mic"
    module = subprocess.run(["pactl", "load-module", "module-null-sink", f"sink_name={microphone}",
                             f"sink_properties=device.description={microphone}"],
                            check=True, capture_output=True, text=True).stdout.strip()
    # An idle null sink suspends and its monitor stops delivering data; the
    # guest's capture would then stall (and with it the hosted driver's
    # playback). A continuous silent stream keeps the virtual microphone live,
    # like a real one; the injected speech mixes over it.
    with open("/dev/zero", "rb") as zero:
        silence = subprocess.Popen(["pacat", "--playback", "--device", microphone, "--raw", "--format=s16le",
                                    "--rate=16000", "--channels=1"], stdin=zero)

    def interrupt(active):
        # Speak over the first reply: follow the guest's output itself (the
        # sink monitor recording, 22050 Hz mono s16le), not its buffered log.
        monitor = out / "monitor.pcm"
        window = 2205 * 2  # 0.1 s
        deadline = time.monotonic() + 600
        while not active.done() and time.monotonic() < deadline:
            size = monitor.stat().st_size if monitor.exists() else 0
            if size >= window:
                with monitor.open("rb") as recording:
                    recording.seek(size - size % 2 - window)
                    samples = array.array("h", recording.read(window))
                if math.sqrt(sum(s * s for s in samples) / len(samples)) > 150:
                    time.sleep(.5)  # into the reply
                    print(f"barge_injected_after_output={size / 44100:.2f}s", flush=True)
                    run("paplay", "--device", microphone, out / "input-2.wav")
                    return
            time.sleep(.05)
        raise ValueError("The first reply did not start playing")

    # Evidence: what the virtual microphone carried, beside the guest's log.
    with (out / "microphone.pcm").open("wb") as recording:
        heard = subprocess.Popen(["parec", "--device", f"{microphone}.monitor", "--raw", "--format=s16le",
                                  "--rate=16000", "--channels=1"], stdout=recording)
    try:
        spoken_run(guest, stage, out, cache, commands, live=True, feed=False,
                   capture=f"{microphone}.monitor", during=interrupt)
    finally:
        heard.terminate()
        heard.wait(timeout=5)
        silence.terminate()
        silence.wait(timeout=5)
        subprocess.run(["pactl", "unload-module", module], check=False)
    trace = guest / "dialogue.log"
    text = trace.read_text(errors="replace")
    require_log(trace, "dialogue_closed=pass")
    expected = ["voice_audio_mode=full echo=none", "voice_duplex=full", "voice_audio_barge=1",
                "ahi_playback=8", "turn=interrupted", "listen_adopted=1 barged=1",
                "voice_audio_listen=utterance", "native_transcript=", "reply=", "ahi_playback=0",
                "reply=", "ahi_playback=0", "voice_audio_closed=pass"]
    offset = 0
    for marker in expected:
        index = text.find(marker, offset)
        if index < 0:
            raise ValueError(f"Missing or out-of-order full-duplex marker: {marker}")
        offset = index + len(marker)
    if text.count("voice_audio_barge=1") != 1:
        raise ValueError("Expected exactly one barge-in (none on the reply nobody interrupted)")
    heard = re.search(r"reply_heard=(.*)$", text, re.M).group(1)
    transcript = re.search(r"^native_transcript=(.*)$", text, re.M).group(1)
    print(f"reply_heard={heard!r} interrupting_transcript={transcript!r}")
    if "nome" not in transcript.casefold():
        raise ValueError("The interrupting speech was not recognized")
    print("FULL DUPLEX PASS", flush=True)


def kitty(image, stage, out, cache):
    """Run the KITTY Workbench client (aros-kitt) on the voice worker: a typed
    turn, then a replayed spoken turn, both spoken back and shown."""
    binary = os.environ.get("KITTY_BINARY")
    if not binary:
        raise ValueError("Set KITTY_BINARY to a KITTY built by aros-kitt (make .kitt-build/kitty)")
    guest = make_guest(image, out)
    shutil.copy2(stage.parent / f"dialogue{LLAMA_VARIANT}/Libs/inference.library", guest / "Libs")
    shutil.copy2(stage / "C/voice-worker", guest / "C")
    # KITTY starts PROGDIR:voice-worker, so it lives beside it in C:.
    shutil.copy2(binary, guest / "C/kitty")
    print(f"KITTY SHA-256: {hashlib.sha256(Path(binary).read_bytes()).hexdigest()}", flush=True)
    if DIALOGUE_MODEL not in DIALOGUE_MODELS:
        raise ValueError(f"INFERENCE_DIALOGUE_MODEL must be one of {sorted(DIALOGUE_MODELS)}")
    shutil.copy2(fixture(cache, DIALOGUE_MODEL), guest / "dialogue.gguf")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + f"\nmemory {DIALOGUE_MODELS[DIALOGUE_MODEL][1]}\n")
    commands = ['C:kitty SYS:dialogue.gguf SPEAK SAY="Olá, quem é você?" QUIT >SYS:kitty-text.log',
                "C:kitty SYS:dialogue.gguf SPEAK LISTEN REPLAY=SYS:stt-fail.pcm QUIT >SYS:kitty-listen.log"]
    spoken_run(guest, stage, out, cache, commands, live=True, feed=False)
    for name, heard in (("kitty-text.log", False), ("kitty-listen.log", True)):
        log = guest / name
        text = log.read_text(errors="replace") if log.exists() else ""
        print(f"--- {name}\n{text}", end="", flush=True)
        markers = ["state=Ready", "reply=", "envelope=", "state=Speaking", "turn_done=0",
                   "worker_exit=0 expunged=1 commands_back=1", "kitty=pass (1 turns)"]
        if heard:
            markers.insert(1, "heard=")
        for marker in markers:
            if marker not in text:
                raise ValueError(f"Missing {marker!r} in {name}")
        # KITTY shows the worker's UTF-8 in the system charset (ISO-8859-1 here).
        raw = log.read_bytes()
        reply = re.search(rb"^reply=(.*)$", raw, re.MULTILINE)
        shown = re.search(rb"^shown=(.*)$", raw, re.MULTILINE)
        if not reply or not shown:
            raise ValueError(f"{name}: missing reply or shown line")
        expected = reply.group(1).decode("utf-8").encode("latin-1", "replace")
        if shown.group(1) != expected:
            raise ValueError(f"{name}: shown {shown.group(1)!r}, expected {expected!r}")
        frames = re.search(r"^display_frames=(\d+)$", text, re.MULTILINE)
        if not frames or int(frames.group(1)) < 10:
            raise ValueError(f"{name}: the display did not follow the reply")
    print("KITTY PASS", flush=True)


def dialogue_stop(image, stage, out, cache):
    guest = make_guest(image, out)
    shutil.copy2(stage.parent / f"dialogue{LLAMA_VARIANT}/Libs/inference.library", guest / "Libs")
    for program in ("voice-dialogue", "voice-worker"):
        shutil.copy2(stage / "C" / program, guest / "C")
    shutil.copy2(fixture(cache, "qwen-ptbr"), guest / "dialogue.gguf")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + "\nmemory 1024\n")
    compile_client(image, stage.parent / "language", ROOT / "tests/voice/dialogue_stop.c",
                   guest / "C/dialogue-stop")
    (guest / "stop-input").write_text("Meu nome é Helena. Cumprimente-me pelo nome.\n/quit\n")
    boot(guest, out, [
        "FailAt 20",
        "Run >NIL: C:voice-dialogue <SYS:stop-input >SYS:stop.log SYS:dialogue.gguf --speak",
        "C:dialogue-stop SYS:stop.log generation_submitted",
    ], xvfb=True, timeout=130)
    require_log(guest / "stop.log", "dialogue_closed=pass")
    trace = (guest / "stop.log").read_text()
    if "request_status=" not in trace or "reply=" in trace or "ahi_playback=" in trace:
        raise ValueError("Stopped generation produced a reply or failed to report cancellation")


def onnxruntime(image, stage, out, _cache):
    guest = make_guest(image, out)
    data = base64.b64decode((ROOT / "tests/fixtures/dynamic-int64.ort.b64").read_text())
    expected = next(line.split()[0] for line in (ORT / "fixture.sha256").read_text().splitlines()
                    if line.endswith(" dynamic-int64.ort"))
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError("ORT fixture SHA-256 mismatch")
    (guest / "dynamic-int64.ort").write_bytes(data)
    shutil.copy2(stage / "C/ort-native-probe", guest / "C")
    verify = runpy.run_path(str(ORT / "run-native.py"))["verify"]
    for mode in ("buffer", "file"):
        flag = "--file " if mode == "file" else ""
        boot(guest, out, [f"C:ort-native-probe >SYS:ort-{mode}.log {flag}SYS:dynamic-int64.ort"],
             timeout=60, stack=262144, xvfb=True, log=f"ort-{mode}.boot.log")
        verify(guest / f"ort-{mode}.log", mode)


def replay(image, stage, out, _cache):
    guest = make_guest(image, out)
    # 80 complete 20 ms blocks at 16 kHz. Include a gap in the VAD control.
    (guest / "silence.pcm").write_bytes(bytes(80 * 320 * 2))
    names = ("aec-aec3",) if stage.name == "webrtc" else ("aec-speex-fixed", "aec-speex-float")
    probes = [stage / "C" / name for name in names]
    commands = []
    for probe in probes:
        shutil.copy2(probe, guest / "C")
        commands.append(f"C:{probe.name} >SYS:{probe.name}.log SYS:silence.pcm "
                        f"SYS:silence.pcm SYS:{probe.name}.pcm --transitions")
    vad = stage / "C/webrtc-vad"
    if stage.name == "webrtc":
        shutil.copy2(vad, guest / "C")
        commands.append("C:webrtc-vad >SYS:vad.log SYS:silence.pcm --gap")
    boot(guest, out, commands)
    for probe in probes:
        require_log(guest / f"{probe.name}.log", "pairing, gap reset, restart and retired generation passed")
        if (guest / f"{probe.name}.pcm").read_bytes() != bytes(80 * 320 * 2):
            raise ValueError(f"{probe.name} did not preserve the silence control")
    if stage.name == "webrtc":
        require_log(guest / "vad.log", "onsets=0 ends=0 gaps=1")


def frontend(image, stage, out, _cache):
    guest = make_guest(image, out)
    shutil.copy2(stage / "C/stt-fbank", guest / "C")
    samples = [((i * 311) % 16000) - 8000 for i in range(16000)]
    (guest / "signal.pcm").write_bytes(struct.pack("<16000h", *samples))
    boot(guest, out, ["C:stt-fbank >SYS:fbank.log SYS:signal.pcm SYS:features.f32",
                      "C:stt-fbank >SYS:repeat.log SYS:signal.pcm SYS:repeat.f32"])
    require_log(guest / "fbank.log", "samples=16000 frames=100 feature_bytes=32000")
    features = (guest / "features.f32").read_bytes()
    if (len(features) != 32000 or features != (guest / "repeat.f32").read_bytes()
            or not all(math.isfinite(value) for (value,) in struct.iter_unpack("<f", features))
            or len(set(struct.iter_unpack("<f", features))) < 2):
        raise ValueError("Invalid or non-deterministic fbank features")


def voice_reference(out, cache):
    uv = shutil.which("uv")
    if uv is None:
        raise ValueError("Install uv to prepare the pinned voice Linux reference")
    environment = out / "venv"
    uv_env = dict(os.environ, UV_CACHE_DIR=str(cache / "uv"))
    run(uv, "venv", "--python", "3.11", environment, env=uv_env)
    python = environment / "bin/python"
    run(uv, "pip", "install", "--python", python, "--require-hashes", "--only-binary", ":all:",
        "-r", ROOT / "tests/voice/jvscribe-requirements.txt", env=uv_env)
    return python


def voice_guest(image, out):
    guest = make_guest(image, out)
    kernel = os.environ.get("AROS_TEST_KERNEL")
    if kernel:
        shutil.copy2(kernel, guest / "boot/linux/kernel")
    if kernel:
        print(f"Guest kernel SHA-256: {hashlib.sha256((guest / 'boot/linux/kernel').read_bytes()).hexdigest()}",
              flush=True)
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + "\nmemory 512\n")
    return guest


def jvscribe_ort(image, stage, out, cache):
    integrated = stage.name.startswith("stt")
    model, tokens, audio_model, audio_config = (
        fixture(cache, name) for name in (
            "jvscribe", "jvscribe-tokens", "piper-faber-model", "piper-faber-config"))
    python = voice_reference(out, cache)
    prepare = ROOT / "tests/voice/jvscribe_fixture.py"
    run(python, prepare, "prepare", model, audio_model, audio_config, out)
    guest = voice_guest(image, out)
    frontend_stage = stage.parent / "jvscribe-frontend"
    shutil.copy2(frontend_stage / "C/stt-fbank", guest / "C")
    if integrated:
        shutil.copy2(stage / "Libs/inference.library", guest / "Libs")
        shutil.copy2(tokens, guest / "tokens.txt")
        probe = guest / "C/jvscribe-library"
        compile_client(image, stage, ROOT / "tests/voice/jvscribe_library.c", probe)
    else:
        probe = stage / "C/ort-native-probe"
        shutil.copy2(probe, guest / "C")
    shutil.copy2(out / f"{model.stem}.basic.ort", guest / "jvscribe.ort")
    print(f"Graph probe: {probe.stat().st_size} bytes", flush=True)
    for sample in ("a", "b"):
        shutil.copy2(out / f"{sample}.pcm", guest)
        boot(guest, out, [
            f"C:stt-fbank >SYS:{sample}.fbank.log SYS:{sample}.pcm SYS:{sample}.f32",
            f"C:{probe.name} >SYS:{sample}.ort.log SYS:jvscribe.ort "
            f"SYS:{sample}.f32 SYS:{sample}.scores" + (" SYS:tokens.txt" if integrated else " --no-arena"),
        ], timeout=90, xvfb=True, log=f"{sample}.boot.log")
        require_log(guest / f"{sample}.fbank.log", "frontend_us=")
        require_log(guest / f"{sample}.ort.log", "library=pass" if integrated else "short_buffer_atomic=pass")
        if integrated:
            require_log(guest / f"{sample}.ort.log", "library_expunged=pass")
        run(python, prepare, "compare", model, tokens, sample, out, guest)


def piper(image, stage, out, cache):
    model, config = (fixture(cache, name) for name in ("piper-faber-model", "piper-faber-config"))
    python = voice_reference(out, cache)
    reference = ROOT / "tests/voice/piper_fixture.py"
    run(python, reference, "prepare", model, config, out)
    guest = voice_guest(image, out)
    shutil.copy2(stage / "Libs/inference.library", guest / "Libs")
    shutil.copy2(out / f"{model.stem}.basic.ort", guest / "faber.ort")
    compile_client(image, stage, ROOT / "tests/voice/piper_library.c", guest / "C/piper-library")
    arguments = []
    for binding in sorted(out.glob("*.in")):
        shutil.copy2(binding, guest)
        arguments.extend((f"SYS:{binding.name}", f"SYS:{binding.stem}.pcm"))
    boot(guest, out, ["C:piper-library >SYS:piper.log SYS:faber.ort " + " ".join(arguments)],
         timeout=120, xvfb=True)
    require_log(guest / "piper.log", "library_expunged=pass")
    if "short_buffer_atomic=pass" not in (guest / "piper.log").read_text():
        raise ValueError("Missing native Piper short-buffer control")
    run(python, reference, "compare", out, guest)


def piper_text(image, stage, out, cache):
    model, config = (fixture(cache, name) for name in ("piper-faber-model", "piper-faber-config"))
    python = voice_reference(out, cache)
    reference = ROOT / "tests/voice/piper_text.py"
    run(python, reference, "prepare", model, config, out)
    guest = voice_guest(image, out)
    phonemizer = stage.parent / "piper-phonemizer"
    shutil.copytree(phonemizer / "Voice", guest / "Voice")
    shutil.copy2(phonemizer / "C/piper-phonemize", guest / "C")
    shutil.copy2(stage / "C/piper-pcm", guest / "C")
    shutil.copy2(stage.parent / "tts/Libs/inference.library", guest / "Libs")
    shutil.copy2(out / f"{model.stem}.basic.ort", guest / "faber.ort")
    shutil.copy2(out / "faber.map", guest)
    commands = []
    jobs = []
    counts = (out / "counts").read_text().split()
    for n in range(1, len(counts) + 1):
        shutil.copy2(out / f"text-{n}", guest)
        commands.append(
            f"C:piper-phonemize >SYS:phoneme-{n}.log SYS:Voice SYS:faber.map SYS:text-{n} SYS:voice-{n}")
        jobs.extend((f"SYS:voice-{n}", f"SYS:voice-{n}.pcm"))
    commands.append("C:piper-pcm >SYS:render.log SYS:faber.ort --join " + " ".join(jobs))
    # Sentences over the model's 256 IDs: one cut at a comma (a real KITTY
    # reply), one without punctuation that must be cut between words.
    long_texts = {
        "long-comma": "Desculpe, como assistente virtual, não tenho a capacidade de fornecer "
                      "informações sobre a hora atual, nem sobre o calendário, nem sobre a "
                      "previsão do tempo para a sua cidade.",
        "long-words": " ".join(["palavra"] * 60) + ".",
    }
    for name, text in long_texts.items():
        (guest / name).write_text(text, encoding="utf-8")
        commands.append(f"C:piper-phonemize >SYS:{name}.log SYS:Voice SYS:faber.map SYS:{name} SYS:{name}")
    commands.append("C:piper-pcm >SYS:long-render.log SYS:faber.ort --join " +
                    " ".join(f"SYS:{name} SYS:{name}.pcm" for name in long_texts))
    (guest / "invalid-utf8").write_bytes(bytes((0xc3, 0x28)))
    commands += [
        "C:piper-phonemize >SYS:invalid.log SYS:Voice SYS:faber.map SYS:invalid-utf8 SYS:invalid",
        "If WARN", "Echo >SYS:invalid-rejected pass", "EndIf",
    ]
    boot(guest, out, commands, timeout=240, xvfb=True)
    require_log(guest / "invalid-rejected", "pass")
    if list(guest.glob("invalid-*.in")):
        raise ValueError("Malformed UTF-8 produced bindings")
    for n, count in enumerate(counts, 1):
        require_log(guest / f"phoneme-{n}.log", f"sentences={count} ")
    require_log(guest / "render.log", "library_expunged=pass")
    for name in long_texts:
        log = (guest / f"{name}.log").read_text()
        pieces = [int(n) for n in re.findall(r"^binding=\S+ tokens=(\d+)$", log, re.MULTILINE)]
        if len(pieces) < 2 or max(pieces) > 256:
            raise ValueError(f"{name}: expected two or more bindings of at most 256 IDs, got {pieces}")
        if not (guest / f"{name}.pcm").is_file() or not (guest / f"{name}.pcm").stat().st_size:
            raise ValueError(f"{name}: no audio rendered")
        print(f"{name} bindings={pieces}", flush=True)
    require_log(guest / "long-render.log", "library_expunged=pass")
    run(python, reference, "compare", out, guest)


def half_duplex(image, stage, out, cache, *, duplex=False):
    stt, tokens, tts, config = (fixture(cache, name) for name in (
        "jvscribe", "jvscribe-tokens", "piper-faber-model", "piper-faber-config"))
    python = voice_reference(out, cache)
    reference = ROOT / "tests/voice/half_duplex_fixture.py"
    run(python, reference, "prepare", stt, tts, config, out)
    guest = voice_guest(image, out)
    stage_ahi(guest)
    for profile in ("stt", "tts"):
        (guest / profile).mkdir()
        shutil.copy2(stage.parent / profile / "Libs/inference.library", guest / profile)
    shutil.copy2(stage.parent / "jvscribe-frontend/C/stt-fbank", guest / "C")
    shutil.copy2(tokens, guest / "tokens.txt")
    shutil.copy2(out / f"{stt.stem}.basic.ort", guest / "jvscribe.ort")
    shutil.copy2(out / f"{tts.stem}.basic.ort", guest / "faber.ort")
    for name in ("response.in", "duplex-response.in", "silence.pcm"):
        shutil.copy2(out / name, guest)

    for filename in ("jvscribe_library", "piper_library"):
        compile_client(image, stage, ROOT / f"tests/voice/{filename}.c",
                       guest / "C" / filename.replace("_", "-"))
    if duplex:
        variant = os.environ.get("AROS_TEST_SPEEX_VARIANT", "float")
        if variant not in ("float", "fixed"):
            raise ValueError("Select float or fixed for AROS_TEST_SPEEX_VARIANT")
        shutil.copy2(stage.parent / f"speexdsp/C/duplex-speex-{variant}", guest / "C/full-duplex")
        print(f"Voice AEC candidate: SpeexDSP {variant}", flush=True)
    else:
        compiler = image.parent / "bin/x86_64-aros-gcc"
        voice = ROOT / "tests/voice"
        run(compiler, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-I", ROOT / "src/voice", voice / "half_duplex_native.c", voice / "ahi_pcm_input.c",
            "-o", guest / "C/half-duplex")

    sink = os.environ.get("AROS_TEST_PULSE_SINK", "RDPSink")
    if not sink or any(not (character.isalnum() or character in "_-.") for character in sink):
        raise ValueError("Invalid PulseAudio sink name")
    monitor = sink + ".monitor"
    alsa = out / "asound.conf"
    alsa.write_text(f"""</usr/share/alsa/alsa.conf>
pcm.vo9_monitor {{ type pulse device "{monitor}" }}
pcm.vo9_output {{ type pulse device "{sink}" }}
pcm.!default {{
    type asym
    playback.pcm "vo9_output"
    capture.pcm "vo9_monitor"
}}
ctl.!default {{ type pulse }}
""")
    if duplex:
        commands = [
            "C:Copy SYS:tts/inference.library SYS:Libs/inference.library QUIET",
            "C:piper-library >SYS:duplex-tts.log SYS:faber.ort SYS:duplex-response.in SYS:response.pcm",
            "C:full-duplex >SYS:echo.log echo SYS:response.pcm SYS:echo-raw.pcm SYS:echo-clean.pcm",
            "C:full-duplex >SYS:barge.log barge SYS:response.pcm SYS:barge-raw.pcm SYS:barge-clean.pcm",
            "C:Copy SYS:stt/inference.library SYS:Libs/inference.library QUIET",
            "C:stt-fbank SYS:barge-speech.pcm SYS:barge.f32",
            "C:jvscribe-library >SYS:barge-stt.log SYS:jvscribe.ort SYS:barge.f32 "
            "SYS:barge.scores SYS:tokens.txt",
        ]
        live_name, ready = "barge.log", "barge_armed=1"
    else:
        commands = ["C:half-duplex >SYS:silence.log SYS:silence.pcm",
                    "C:half-duplex >SYS:live.log --live"]
        live_name, ready = "live.log", "ahi_capture_rate=16000 start=0"
    env = dict(os.environ, ALSA_CONFIG_PATH=str(alsa))
    with (out / "monitor.pcm").open("wb") as recording:
        recorder = subprocess.Popen(["parec", "--device", monitor, "--raw", "--format=s16le",
                                     "--rate=22050", "--channels=1"], stdout=recording)
        try:
            with ThreadPoolExecutor(max_workers=1) as executor:
                turn = executor.submit(boot, guest, out, commands, timeout=130, xvfb=True,
                                       extra_env=env)
                deadline = time.monotonic() + (90 if duplex else 40)
                while time.monotonic() < deadline and not turn.done():
                    path = guest / live_name
                    if path.exists() and ready in path.read_text():
                        run("paplay", "--device", sink, out / "a.wav")
                        break
                    time.sleep(0.025)
                turn.result()
            if recorder.poll() is not None:
                raise ValueError("Pulse monitor recorder exited during the turn")
        finally:
            recorder.terminate()
            recorder.wait(timeout=5)

    if duplex:
        require_log(guest / "duplex-tts.log", "library_expunged=pass")
        require_log(guest / "echo.log", "duplex_closed=pass")
        require_log(guest / "barge.log", "duplex_closed=pass")
        require_log(guest / "barge-stt.log", "native_transcript=olá mundo")
        run(python, reference, "check-duplex", out, guest)
        return

    require_log(guest / "silence.log", "turn=silent_no_reply")
    live = (guest / "live.log").read_text()
    print(live, end="", flush=True)
    expected = ("phase=capture", "ahi_stop=0", "after_stop=0", "phase=input_closed",
                "phase=recognize", "turn_transcript=olá mundo", "phase=synthesize",
                "phase=playback", "ahi_playback=0", "turn=complete")
    previous = -1
    for marker in expected:
        position = live.find(marker, previous + 1)
        if position < 0:
            raise ValueError(f"Missing or out-of-order phase: {marker!r}")
        previous = position
    require_log(guest / "turn-stt.log", "library_expunged=pass")
    require_log(guest / "turn-tts.log", "library_expunged=pass")
    run(python, reference, "check", out, guest)


CHECKS = {"core": core, "language": language, "language-admission": language_admission, "language-reuse": language_reuse, "model-query": model_query, "voice-dialogue": voice_dialogue,
          "voice-dialogue-ptbr": voice_dialogue_ptbr,
          "spoken-dialogue": partial(voice_dialogue_ptbr, spoken=True),
          "live-dialogue": partial(voice_dialogue_ptbr, spoken=True, live=True), "onnxruntime": onnxruntime,
          "automatic-dialogue": partial(voice_dialogue_ptbr, spoken=True, live=True, automatic=True),
          "dialogue-stop": dialogue_stop, "worker-control": worker_control, "kitty": kitty, "handsfree": handsfree, "full-duplex-route": full_duplex,
          "webrtc": replay, "speexdsp": replay, "jvscribe-frontend": frontend,
          "jvscribe-ort": jvscribe_ort, "stt": jvscribe_ort, "tts": piper, "piper-text": piper_text,
          "half-duplex": half_duplex, "full-duplex": partial(half_duplex, duplex=True)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=CHECKS)
    args = parser.parse_args()
    try:
        image = Path(os.environ["AROS_SDK"]).expanduser().resolve(strict=True) / "guest"
        key = "voice-dialogue" if args.profile in ("voice-dialogue-ptbr", "spoken-dialogue", "live-dialogue", "automatic-dialogue", "dialogue-stop", "worker-control", "kitty", "handsfree", "full-duplex-route") else args.profile
        if key in ("core", "language"):
            if os.environ.get("INFERENCE_TEST_ALLOCATIONS") == "1":
                key += "-alloc"
            if os.environ.get("INFERENCE_TRACE_REQUESTS") == "1":
                key += "-trace"
        if key in ("language-admission", "language-reuse"):
            key = "language"
        if key == "model-query":
            key = "dialogue" + LLAMA_VARIANT
        if key.startswith("language"):
            key += LLAMA_VARIANT
        stage = BUILD / "hosted-x86_64" / ("stt" if key in ("half-duplex", "full-duplex") else key)
        parent = BUILD / "work/checks"
        parent.mkdir(parents=True, exist_ok=True)
        out = Path(mkdtemp(prefix=f"{args.profile}-", dir=parent))
        print(f"Native test evidence: {out}", flush=True)
        CHECKS[args.profile](image, stage, out, BUILD / "downloads/test-fixtures")
        print(f"PASS hosted-x86_64 {args.profile}", flush=True)
    except (KeyError, ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Native check failed: {error}\n")


if __name__ == "__main__":
    main()
