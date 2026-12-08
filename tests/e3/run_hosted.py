import argparse
import importlib.util
import subprocess
import sys
import time
from pathlib import Path

# Run one bounded diagnostic in a pre-staged, writable guest copy.
parser = argparse.ArgumentParser(description="Run commands in a persistent writable AROS guest copy")
parser.add_argument("--timeout", type=float, default=12)
parser.add_argument("guest", type=Path)
parser.add_argument("log", type=Path)
parser.add_argument("commands", nargs="+")
args = parser.parse_args()
if args.timeout <= 0:
    parser.error("--timeout must be positive")
root = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("verify", root / "scripts/verify-e1.py")
verify = importlib.util.module_from_spec(spec)
spec.loader.exec_module(verify)
guest, log = args.guest.resolve(), args.log.resolve()
(guest / "S/Startup-Sequence").write_text("\n".join(args.commands + ["C:Shutdown"]) + "\n")
with log.open("wb") as out:
    p = subprocess.Popen(["./boot/linux/AROSBootstrap"], cwd=guest,
                         stdin=subprocess.PIPE, stdout=out, stderr=out, start_new_session=True)
    try:
        p.stdin.write(b"Execute S:Startup-Sequence\nEndCLI\n")
        p.stdin.close()
        deadline = time.monotonic() + args.timeout
        while p.poll() is None and time.monotonic() < deadline:
            if verify.CRASH.search(log.read_text(errors="replace")):
                break
            time.sleep(.025)
        if p.poll() != 0 or verify.CRASH.search(log.read_text(errors="replace")):
            sys.exit(1)
    finally:
        if p.poll() is None:
            verify.stop(p)
