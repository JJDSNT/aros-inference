#!/usr/bin/env python3
"""Exercise an AI-free library with legacy and owner-held runtime bases."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*command, **options):
    return subprocess.run(command, check=True, **options)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk", type=Path)
    parser.add_argument("genmodule", type=Path)
    args = parser.parse_args()
    sdk = args.sdk.resolve(strict=True)
    checks = ROOT / ".inference-build/issue-0029"
    run(Path.home() / "aros-sdk/tools/disk-check.sh", ROOT / ".inference-build")
    checks.mkdir(parents=True, exist_ok=True)
    output = Path(tempfile.mkdtemp(prefix="resident-crt-", dir=checks))
    fixture = output / "probe"
    run("sh", Path(__file__).with_name("build.sh"), sdk, args.genmodule.resolve(strict=True), fixture)
    print(f"CRT evidence: {output}", flush=True)
    for variant in ("legacy", "owner"):
        test_variant(sdk, fixture, output / variant, variant)
    return 0


def test_variant(sdk, fixture, output, variant):
    guest, upper, work = (output / name for name in ("guest", "upper", "work"))
    for path in (guest, upper, work):
        path.mkdir(parents=True)
    lower = ":".join(str(layer) for layer in (fixture / variant, fixture / "client", sdk / "guest"))
    run("mount", "-t", "overlay", "overlay", "-o",
        f"userxattr,lowerdir={lower},upperdir={upper},workdir={work}", guest)
    try:
        args = [
            "crtprobe init", "crtprobe read", "crtprobe read",
            "Run crtprobe hold-a", "Run crtprobe hold-b",
            "Wait 2 SECS", "crtprobe read", "crtprobe release",
            "Run crtprobe expunge", "Wait 1 SECS",
            "crtprobe init", "crtprobe read", "crtprobe expunge",
        ]
        log = output / "boot.log"
        run(sys.executable, ROOT / "tests/e3/run_hosted.py", "--timeout", "20", guest, log,
            "FailAt 21", "Stack 262144", "Assign ENV: RAM:", "Assign T: RAM:", *args)
        reports = sorted(guest.glob("probe-*.log"))
        for report in reports:
            shutil.copy2(report, output / report.name)
        data = "".join(report.read_text(errors="replace") for report in reports)
        print(f"{variant}:\n" + "\n".join(line for line in data.splitlines() if line.startswith("CRT ")))
        if variant == "legacy":
            if "CRT read mask=53 PASS" not in data:
                raise RuntimeError("legacy negative control did not retain the first consumer's umask")
        else:
            expected = {"init": 2, "read": 4, "hold-a": 1, "hold-b": 1, "release": 1, "expunge": 2}
            for action, count in expected.items():
                if data.count(f"CRT {action} mask=12 PASS") != count:
                    raise RuntimeError(f"owner verification failed for {action}")
            if "mask=53" in data or " FAIL" in data:
                raise RuntimeError("owner probe leaked runtime state or returned a failure")
    finally:
        run("umount", guest)


if __name__ == "__main__":
    if os.environ.get("INFERENCE_CRT_NAMESPACE") != "1":
        environment = dict(os.environ, INFERENCE_CRT_NAMESPACE="1")
        for variable in ("DISPLAY", "WAYLAND_DISPLAY"):
            environment.pop(variable, None)
        os.execvpe("unshare", ["unshare", "-Urm", sys.executable, *sys.argv], environment)
    raise SystemExit(main())
