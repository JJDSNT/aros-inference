"""VO10 probe on the real acoustic path (owner's speakers and microphone).

Usage:
  python3 tests/voice/acoustic_duplex.py prepare CHECK_DIR WORK
  python3 tests/voice/acoustic_duplex.py run WORK [ECHO_RUNS BARGE_RUNS]
  python3 tests/voice/acoustic_duplex.py analyze WORK

CHECK_DIR is the work directory of a passing `make check-hosted-x86_64-full-duplex`
(its guest holds the probe, the SpeexDSP candidate, the rendered reply and the
STT helpers). `prepare` copies that guest. `run` boots it on the desktop
(DISPLAY=:0), capturing from the Windows microphone (RDPSource) and playing to
the speakers (RDPSink): first echo-only runs, where the person stays silent
while the reply plays, then barge-in runs, where the person says "olá mundo"
over the reply. The AROS window shows what to do before each run.
`analyze` reports, per run, the estimated echo delay, the echo reduction of the
canceller (raw versus cleaned energy after calibration), whether the detector
fired, where, and the transcript of the interrupting speech.

This is a diagnostic of the acoustic path, not a qualification: one room, one
microphone, one speaker setup.
"""
import math
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RATE, FRAME, CALIBRATION = 16000, 320, 60


def prepare(check, work):
    # A check keeps only what its guest wrote; a full guest is kept only
    # when the check ran with INFERENCE_KEEP_GUEST=1 (tests/guest.py).
    source = Path(check) / "full-guest"
    if not (source / "C/full-duplex").exists():
        raise SystemExit(f"{source} has no full-duplex probe; rerun the check with INFERENCE_KEEP_GUEST=1")
    work = Path(work)
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    shutil.copytree(source, work / "guest", symlinks=True)
    for stale in (work / "guest").glob("*.log"):
        stale.unlink()
    (work / "asound.conf").write_text("""</usr/share/alsa/alsa.conf>
pcm.room_in { type pulse device "RDPSource" }
pcm.room_out { type pulse device "RDPSink" }
pcm.!default {
    type asym
    playback.pcm "room_out"
    capture.pcm "room_in"
}
ctl.!default { type pulse }
""")
    print(f"prepared {work}")


def run(work, echo_runs=3, barge_runs=3):
    work = Path(work)
    commands = ["FailAt 21",
                "Echo \"*N*N=== KITTY acoustic test (VO10 probe) ===\"",
                "Echo \"The assistant will play a phrase several times through your speakers.\""]
    for i in range(1, echo_runs + 1):
        commands += [f"Echo \"*N[{i}/{echo_runs}] ECHO ONLY: stay SILENT while the phrase plays (8 s).\"",
                     "Wait 3",
                     f"C:full-duplex >SYS:echo{i}.log echo SYS:response.pcm SYS:echo{i}-raw.pcm SYS:echo{i}-clean.pcm",
                     f"Echo \"   done ({i}/{echo_runs})\""]
    for i in range(1, barge_runs + 1):
        commands += [f"Echo \"*N[{i}/{barge_runs}] INTERRUPT: about 3 s after the phrase starts, say *\"olá mundo*\" over it.\"",
                     "Wait 4",
                     f"C:full-duplex >SYS:barge{i}.log barge SYS:response.pcm SYS:barge{i}-raw.pcm SYS:barge{i}-clean.pcm",
                     f"C:Copy SYS:barge-speech.pcm SYS:barge{i}-speech.pcm QUIET",
                     f"Echo \"   done ({i}/{barge_runs})\""]
    commands += ["Echo \"*NTranscribing the interruptions...\"",
                 "C:Copy SYS:stt/inference.library SYS:Libs/inference.library QUIET"]
    for i in range(1, barge_runs + 1):
        commands += [f"C:stt-fbank SYS:barge{i}-speech.pcm SYS:barge{i}.f32",
                     f"C:jvscribe-library >SYS:barge{i}-stt.log SYS:jvscribe.ort SYS:barge{i}.f32 "
                     f"SYS:barge{i}.scores SYS:tokens.txt"]
    commands += ["Echo \"*NTest finished. The window will close.\"", "Wait 3"]
    env = dict(os.environ, DISPLAY=os.environ.get("DISPLAY", ":0"),
               ALSA_CONFIG_PATH=str(work / "asound.conf"))
    timeout = 60 + 20 * (echo_runs + barge_runs) + 30 * barge_runs
    subprocess.run([sys.executable, ROOT / "tests/e3/run_hosted.py", "--timeout", str(timeout),
                    work / "guest", work / "boot.log", *commands], env=env, check=False)


def energy(path, skip):
    data = Path(path).read_bytes()[skip * FRAME * 2:]
    samples = struct.unpack(f"<{len(data) // 2}h", data[:len(data) // 2 * 2])
    return sum(s * s for s in samples) / max(1, len(samples))


def analyze(work):
    guest = Path(work) / "guest"
    for kind in ("echo", "barge"):
        for log in sorted(guest.glob(f"{kind}[0-9]*.log")):
            if log.name.endswith("-stt.log"):
                continue
            name = log.stem
            text = log.read_text(errors="replace")
            delay = re.search(r"echo_delay_samples=(-?\d+) correlation=(\S+)", text)
            onset = re.search(r"capture_blocks=(\d+) overlapping_blocks=(\d+) after_onset_blocks=(\d+) onset=(\d+)", text)
            barge = re.search(r"barge_block=(\d+) playback_abort=(-?\d+) played_samples=(\d+)", text)
            unexpected = re.search(r"unexpected_echo_onset=(\d+)", text)
            raw, clean = guest / f"{name}-raw.pcm", guest / f"{name}-clean.pcm"
            reduction = None
            if raw.exists() and clean.exists():
                # Before any interruption: the calibration and armed span only.
                end = int(onset.group(4)) if onset and int(onset.group(4)) else None
                r, c = energy(raw, CALIBRATION), energy(clean, CALIBRATION)
                if end:
                    size = (end - CALIBRATION) * FRAME * 2
                    rb = raw.read_bytes()[CALIBRATION * FRAME * 2:][:size]
                    cb = clean.read_bytes()[CALIBRATION * FRAME * 2:][:size]
                    r = sum(s * s for s in struct.unpack(f"<{len(rb) // 2}h", rb)) / max(1, len(rb) // 2)
                    c = sum(s * s for s in struct.unpack(f"<{len(cb) // 2}h", cb)) / max(1, len(cb) // 2)
                reduction = 10 * math.log10(r / c) if r > 0 and c > 0 else None
            transcript = ""
            stt = guest / f"{name}-stt.log"
            if stt.exists():
                m = re.search(r"native_transcript=(.*)", stt.read_text(errors="replace"))
                transcript = m.group(1) if m else "(none)"
            closed = "duplex_closed=pass" in text
            print(f"{name:8} delay={delay.group(1) + ' samples (' + str(round(int(delay.group(1)) / 16, 1)) + ' ms) corr=' + delay.group(2) if delay else '-':40} "
                  f"reduction={reduction:.1f} dB " if reduction is not None else f"{name:8} reduction=- ", end="")
            print(f"onset={onset.group(4) if onset else '-'} unexpected={unexpected.group(1) if unexpected else 0} "
                  f"abort={barge.group(2) if barge else '-'} closed={int(closed)} transcript={transcript!r}")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    command = sys.argv[1]
    if command == "prepare" and len(sys.argv) == 4:
        prepare(sys.argv[2], sys.argv[3])
    elif command == "run":
        run(sys.argv[2], *(int(v) for v in sys.argv[3:5]))
    elif command == "analyze":
        analyze(sys.argv[2])
    else:
        raise SystemExit(__doc__)
