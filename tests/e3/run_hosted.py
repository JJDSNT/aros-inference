import importlib.util
import subprocess
import sys
import time
from pathlib import Path

# Run one bounded diagnostic in a pre-staged, writable guest copy.
if len(sys.argv) < 4:
    sys.exit("usage: run_hosted.py <guest-copy> <bootstrap-log> <startup-command>...")
root = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("verify", root / "scripts/verify-e1.py")
verify = importlib.util.module_from_spec(spec)
spec.loader.exec_module(verify)
guest, log = (Path(arg).resolve() for arg in sys.argv[1:3])
(guest / "S/Startup-Sequence").write_text("\n".join(sys.argv[3:] + ["C:Shutdown"]) + "\n")
with log.open("wb") as out:
    p = subprocess.Popen(["./boot/linux/AROSBootstrap"], cwd=guest,
                         stdin=subprocess.PIPE, stdout=out, stderr=out, start_new_session=True)
    try:
        p.stdin.write(b"Execute S:Startup-Sequence\nEndCLI\n")
        p.stdin.close()
        deadline = time.monotonic() + 12
        while p.poll() is None and time.monotonic() < deadline:
            if verify.CRASH.search(log.read_text(errors="replace")):
                break
            time.sleep(.025)
        if p.poll() != 0 or verify.CRASH.search(log.read_text(errors="replace")):
            sys.exit(1)
    finally:
        if p.poll() is None:
            verify.stop(p)
