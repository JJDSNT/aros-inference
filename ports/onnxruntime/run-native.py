#!/usr/bin/env python3
"""Stage the INT64 control in a writable AROS hosted guest and verify both input paths."""
import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def verify(path, mode):
    output = path.read_text()
    print(output, end="", flush=True)
    if not all(f"rank=1 extent={length} int64=pass" in output for length in (1, 5)):
        raise ValueError(f"The {mode} probe did not pass both INT64 comparisons")
    if not re.search(rf"runtime=1\.20\.1 input={mode}\b", output):
        raise ValueError(f"The {mode} probe did not report the expected runtime and loading path")
    samples = re.search(r"guest_free_before=(\d+) guest_free_with_session=(\d+)\n"
                        r"guest_free_after_release=(\d+)", output)
    if not samples:
        raise ValueError(f"The {mode} probe did not capture all memory samples")
    before, live, after = map(int, samples.groups())
    print(f"{mode}: guest_free_delta_live={before - live} guest_free_delta_after_release={before - after}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path, help="The build.py work directory with ORT and fixture")
    parser.add_argument("guest", type=Path, help="A writable copy of the matched AROS hosted image")
    args = parser.parse_args()

    work, guest = args.work.resolve(), args.guest.resolve()
    executable = work / "aros/MinSizeRel/ort-native-probe"
    fixture = work / "fixture/dynamic-int64.ort"
    startup = guest / "S/Startup-Sequence"
    original = startup.read_bytes()
    shutil.copy2(executable, guest / "C/ort-native-probe")
    shutil.copyfile(fixture, guest / "dynamic-int64.ort")
    for mode in ("buffer", "file"):
        (guest / f"ort-{mode}.log").write_text("")
    print(f"ort-native-probe bytes={executable.stat().st_size}", flush=True)

    # The common runner fails a boot on a trap or timeout. Require positive
    # markers as DOS errors in an individual command can still allow Shutdown.
    try:
        subprocess.run([
            sys.executable, str(ROOT / "tests/e3/run_hosted.py"), "--timeout", "20",
            str(guest), str(work / "ort-boot.log"), "FailAt 21", "Stack 262144",
            "C:ort-native-probe >SYS:ort-buffer.log SYS:dynamic-int64.ort",
            "C:ort-native-probe >SYS:ort-file.log --file SYS:dynamic-int64.ort",
        ], check=True)
    finally:
        startup.write_bytes(original)

    for mode in ("buffer", "file"):
        result = guest / f"ort-{mode}.log"
        log = work / result.name
        shutil.copyfile(result, log)
        verify(log, mode)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
