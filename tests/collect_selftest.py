#!/usr/bin/env python3
"""Self-test of the collection of superseded content-keyed builds (ISSUE-0030).

Builds a fake .inference-build tree and checks that collect() removes only
directories that are unpublished, unused by the current build, not reached
through an alias and older than the two most recent of their family.
"""
import os
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build_support"))
import driver  # noqa: E402


def check(condition, message):
    if not condition:
        raise SystemExit(f"FAIL {message}")
    print(f"ok {message}", flush=True)


def key(n):
    return f"{n:020x}"


def main():
    with tempfile.TemporaryDirectory(prefix="collect-selftest-") as directory:
        build = Path(directory)
        driver.BUILD = build
        work = build / "work"
        now = time.time()

        ages = {}

        def make(relative, age):
            path = work / relative
            (path / "stage").mkdir(parents=True)
            ages[path] = age
            return path

        piper = [make(f"piper-ort-{key(i)}", 100 * i) for i in range(1, 6)]
        ort = [make(f"ort-runtime-{key(i)}", 100 * i) for i in range(1, 5)]
        ports = [make(key(100 + i), 100 * i) for i in range(1, 5)]
        language = [make(f"{ports[3].name}/language-{key(200 + i)}", 100 * i) for i in range(1, 5)]
        (work / "checks/run-1").mkdir(parents=True)
        (work / "notes").mkdir()
        (build / "hosted-x86_64").mkdir()
        (build / "hosted-x86_64/piper-ort").symlink_to(piper[4] / "stage")
        (build / "hosted-x86_64/language").symlink_to(language[3] / "stage")
        (work / f"ort-runtime-{key(99)}").symlink_to(ort[2].name)
        driver.USED.clear()
        driver.keyed(ort[3])
        for path, age in ages.items():
            os.utime(path, (now - age, now - age))
        driver.collect()

        exists = lambda paths: [path.exists() for path in paths]
        check(exists(piper) == [True, True, False, False, True], "piper: two most recent and the published one stay")
        check(exists(ort) == [True, True, True, True], "ort: two most recent, the aliased and the one this build used (oldest) stay")
        check(exists(ports) == [True, True, False, True], "ports: two most recent and the one holding a published stage stay")
        check(exists(language) == [True, True, False, True], "language profiles inside ports are collected the same way")
        check((work / "checks/run-1").is_dir() and (work / "notes").is_dir(), "unkeyed directories are left alone")
    print("PASS collect", flush=True)


if __name__ == "__main__":
    main()
