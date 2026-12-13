#!/usr/bin/env python3
"""Boot a scratch hosted AROS image and compare every verified E1 logit."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
import guest as guest_layers  # noqa: E402
from guest import place  # noqa: E402
EVIDENCE = ROOT / "AI_context/research/evidence"
CRASH = re.compile(r"Trap signal|\[UserAlert\]|task suspended|Guru Meditation|Segmentation fault", re.I)
FIXTURE_SHA256 = "7738573de8c35ced18fd9df357400d105203bb00495dcda74417df4772fefc87"


def stop(process):
    os.killpg(process.pid, signal.SIGTERM)
    try:
        process.wait(timeout=1)
    except subprocess.TimeoutExpired:
        os.killpg(process.pid, signal.SIGKILL)
        process.wait()


def run(guest, output, stage, weights, cycles, snn_model=None):
    place(stage / "Libs/inference.library", guest / "Libs")
    place(stage / "C/inferencetest", guest / "C")
    place(weights, guest / "e1-weights.bin")
    names = [f"e1-cycle-{i}.log" for i in range(1, cycles + 1)]
    for name in names:
        (guest / name).unlink(missing_ok=True)
    commands = ["FailAt 21", "C:Stack 131072"]
    commands.extend(
        f"C:inferencetest >SYS:{name} SYS:e1-weights.bin --verify" for name in names
    )
    if snn_model:
        place(stage / "C/snntest", guest / "C")
        place(snn_model, guest / "e2-model.lif")
        (guest / "e2-snn.log").unlink(missing_ok=True)
        (guest / "e2-coexist.log").unlink(missing_ok=True)
        commands.append("C:snntest >SYS:e2-snn.log SYS:e2-model.lif --coexist")
    commands.append("C:Shutdown")
    (guest / "S/Startup-Sequence").write_text("\n".join(commands) + "\n")

    bootstrap = output / "bootstrap.log"
    with bootstrap.open("wb") as log:
        process = subprocess.Popen(
            ["/usr/bin/time", "-f", "host_peak_rss_kib=%M host_elapsed_s=%e",
             "-o", str(output / "host-memory.log"), "./boot/linux/AROSBootstrap"],
            cwd=guest, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT,
            start_new_session=True,
        )
        process.stdin.write(b"Execute S:Startup-Sequence\nEndCLI\n")
        process.stdin.close()
        deadline = time.monotonic() + 20
        try:
            while process.poll() is None:
                if CRASH.search(bootstrap.read_text(errors="replace")):
                    raise RuntimeError("guest crash")
                if time.monotonic() >= deadline:
                    raise RuntimeError("guest timeout")
                time.sleep(0.025)
        finally:
            if process.poll() is None:
                stop(process)
            for name in names + (["e2-snn.log", "e2-coexist.log"] if snn_model else []):
                if (guest / name).exists():
                    shutil.copy2(guest / name, output / name)
    if process.returncode or CRASH.search(bootstrap.read_text(errors="replace")):
        raise RuntimeError(f"guest exit {process.returncode}. See {bootstrap}")
    for name in names:
        body = (output / name).read_text()
        if "INFERENCE E1 COMPLETE" not in body or "\nFAIL " in body:
            raise RuntimeError(f"verification failed. See {output / name}")
    if snn_model:
        body = (output / "e2-snn.log").read_text()
        if "INFERENCE SNN COMPLETE" not in body or "FAIL " in body:
            raise RuntimeError(f"SNN verification failed. See {output / 'e2-snn.log'}")
    with (output / "comparison.log").open("w") as log:
        subprocess.run(
            [sys.executable, EVIDENCE / "e1-probe/compare.py",
             EVIDENCE / "e1-2026-12-07/mnist-reference.log",
             *(output / name for name in names + (["e2-coexist.log"] if snn_model else []))],
            stdout=log, stderr=subprocess.STDOUT, check=True,
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="source AROS hosted image root")
    parser.add_argument("stage", type=Path, help="E1 build's stage or stage-test directory")
    parser.add_argument("weights", type=Path, help="converted pinned mnist.bin")
    parser.add_argument("output", type=Path, help="new directory for raw logs")
    parser.add_argument("--cycles", type=int, choices=range(1, 6), default=1)
    parser.add_argument("--snn-model", type=Path, help="independent synthetic E2 model")
    parser.add_argument("--guest-dir", type=Path, help="new persistent writable image copy")
    parser.add_argument("--snn-only", action="store_true",
                        help="run SNN and its nested ncnn client without a prior E1 lifecycle test")
    args = parser.parse_args()
    guest_layers.enter_namespace()
    if args.snn_only and not args.snn_model:
        parser.error("--snn-only requires --snn-model")
    cycles = 0 if args.snn_only else args.cycles
    if hashlib.sha256(args.weights.read_bytes()).hexdigest() != FIXTURE_SHA256:
        parser.error("weights differ from the pinned reference artifact")
    output = args.output.resolve()
    output.mkdir(parents=True)
    if args.snn_model and not args.guest_dir:
        parser.error("E2 requires a persistent --guest-dir")
    if args.guest_dir:
        guest = args.guest_dir.resolve()
        # A guest the caller already composed is used as it is; otherwise
        # this run composes a new one there (tests/guest.py).
        if not guest.exists():
            guest = guest_layers.make(args.image, guest.parent, guest.name)
        run(guest, output, args.stage, args.weights, cycles, args.snn_model)
    else:
        with tempfile.TemporaryDirectory(prefix="inference-e1-") as directory:
            guest = guest_layers.make(args.image, Path(directory))
            run(guest, output, args.stage, args.weights, args.cycles)
            guest_layers.finish()
    print(output / "comparison.log")


if __name__ == "__main__":
    main()
