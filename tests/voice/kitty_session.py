#!/usr/bin/env python3
"""Interactive KITTY session with the owner (not an automated check).

Stages the same guest as the hosted voice checks (inference.library, voice
worker, audio process, speech models, wake model with its descriptor) plus
KITTY, then boots hosted AROS on the WSLg desktop (DISPLAY) with ALSA on
the real Windows route: capture from RDPSource, playback to RDPSink.

    INFERENCE_DIALOGUE_MODEL=qwen15-ptbr INFERENCE_LLAMA_SIMD=avx2 \\
    AROS_SDK=~/aros-sdk/hosted-x86_64/current KITTY_BINARY=~/aros-kitt/.kitt-build/kitty \\
    python3 tests/voice/kitty_session.py --duplex full --echo-guard 0

Evidence (KITTY.log, kitty.log, boot.log) stays in the printed directory.
Recordings of the owner's voice are never written by this script.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import mkdtemp

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hosted  # noqa: E402

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("--duplex", choices=("half", "full"), default="half")
parser.add_argument("--echo-guard", default="0.6", help="seconds (half duplex); 0 disables (headset)")
parser.add_argument("--wake-dir", type=Path, default=hosted.WAKE_DIR,
                    help="directory with hey.ifg (or --wake-model)")
parser.add_argument("--wake-model", type=Path, help="an IFG1 wake model with its .json descriptor beside it")
parser.add_argument("--minutes", type=float, default=30)
parser.add_argument("--no-handsfree", action="store_true", help="start with the Talk button only")
args = parser.parse_args()

binary = os.environ.get("KITTY_BINARY")
if not binary:
    sys.exit("Set KITTY_BINARY to a KITTY built by aros-kitt")
if not os.environ.get("DISPLAY"):
    sys.exit("No DISPLAY: run from WSLg")
image = Path(os.environ["AROS_SDK"]).expanduser().resolve(strict=True) / "guest"
stage = hosted.BUILD / "hosted-x86_64/voice-dialogue"
hosted.guest_layers.check_space(hosted.BUILD)
hosted.guest_layers.enter_namespace()
hosted.guest_layers.prune(hosted.BUILD / "work/checks")
out = Path(mkdtemp(prefix="kitty-session-", dir=hosted.BUILD / "work/checks"))
print(f"Session evidence: {out}", flush=True)
guest = hosted.make_guest(image, out)
hosted.place(stage.parent / f"dialogue{hosted.LLAMA_VARIANT}/Libs/inference.library", guest / "Libs")
hosted.place(stage / "C/voice-worker", guest / "C")
hosted.place(binary, guest / "C/kitty")
hosted.place(hosted.fixture(hosted.BUILD / "downloads/test-fixtures", hosted.DIALOGUE_MODEL), guest / "dialogue.gguf")
config = guest / "boot/linux/AROSBootstrap.conf"
config.write_text(config.read_text() + f"\nmemory {hosted.DIALOGUE_MODELS[hosted.DIALOGUE_MODEL][1]}\n")


def stage_wake(python):
    if args.wake_model:
        hosted.place(args.wake_model, guest / "Voice/wake.ifg")
        hosted.place(args.wake_model.with_suffix(".json"), guest / "Voice/wake.json")
        return
    hosted.place(args.wake_dir / "hey.ifg", guest / "Voice/wake.ifg")
    archive = Path(os.environ.get("VOICE_WAKE_ARCHIVE", hosted.ROOT / ".voice-work/inputs/aros-tiny-kws.tar.gz"))
    import tarfile
    with tarfile.open(archive) as source:
        member = next(m for m in source.getmembers()
                      if m.name.endswith("models/examples/hey_assistant/metadata.json"))
        (out / "hey-metadata.json").write_bytes(source.extractfile(member).read())
    hosted.run(python, hosted.ROOT / "tests/voice/wake_metadata.py", out / "hey-metadata.json",
               guest / "Voice/wake.json", "--phrase", "Hey assistant", "--language", "en", "--threshold", "0.8",
               "--source", "tiny-keyword-spotting a15fe434 example hey_assistant",
               "--license", "GPL-3.0 project; weights under review")


def interactive_boot(guest, out, commands, timeout=35, stack=1048576, xvfb=False, log="boot.log", extra_env=None):
    # The real Windows route, on the owner's desktop.
    alsa = out / "asound-session.conf"
    alsa.write_text('</usr/share/alsa/alsa.conf>\n'
                    'pcm.!default { type asym capture.pcm { type pulse device "RDPSource" } '
                    'playback.pcm { type pulse device "RDPSink" } }\nctl.!default { type pulse }\n')
    env = dict(os.environ, ALSA_CONFIG_PATH=str(alsa))
    session = [f"SetEnv VoiceDuplex {args.duplex}", f"SetEnv VoiceEchoGuard {args.echo_guard}",
               f"C:kitty SYS:dialogue.gguf SPEAK{'' if args.no_handsfree else ' HANDSFREE'} >SYS:kitty.log"]
    subprocess.run([sys.executable, hosted.ROOT / "tests/e3/run_hosted.py", "--timeout", str(args.minutes * 60),
                    guest, out / log, "FailAt 21", f"Stack {stack}", *session], env=env, check=False)


hosted.boot = interactive_boot
# The staging of the live checks (speech models, STT, audio process); no
# harness speech is played: the owner speaks.
hosted.spoken_run(guest, stage, out, hosted.BUILD / "downloads/test-fixtures", [], live=True, feed=False,
                  before_boot=stage_wake)
for name in ("kitty.log", "KITTY.log"):
    if (guest / name).exists():
        shutil.copy2(guest / name, out / name)
print(f"Session ended. Evidence: {out}", flush=True)
