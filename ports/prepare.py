#!/usr/bin/env python3
"""Prepare verified native-port source trees for existing build consumers."""
import argparse
import hashlib
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from acquire import PORTS, acquire

ROOT = PORTS.parent
PATCHES = {
    "espeak-ng": PORTS / "espeak-ng/aros.patch",
    "llama": ROOT / "tests/e4/aros-static.patch",
}


def prepare(cache, name, destination, **options):
    archive = acquire(cache, name, **options)
    patch = PATCHES.get(name)
    with archive.open("rb") as source:
        stamp = hashlib.file_digest(source, "sha256").hexdigest() + "\n"
    if patch:
        stamp += hashlib.sha256(patch.read_bytes()).hexdigest() + "\n"
    marker = ".inference-input"
    if destination.exists():
        if (destination / marker).read_text() != stamp:
            raise ValueError(f"Source or patch changed for {destination}; use a new destination")
        return destination
    destination.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=destination.parent) as staging:
        stage = Path(staging) / "source"
        stage.mkdir()
        if archive.suffix == ".zip":
            subprocess.run(["unzip", "-q", archive, "-d", stage], check=True)
            [stage] = stage.iterdir()
        else:
            files = {
                "gcc": ["gcc-10.5.0/libgcc", "gcc-10.5.0/include"],
                "aros": ["AROS-cf305037adbc34dbe47cc1777f2a560eda58232d/tools/genmodule"],
            }.get(name, [])
            subprocess.run(["tar", "-xf", archive, "-C", stage, "--strip-components=1",
                            *files], check=True)
        if patch:
            with patch.open("rb") as changes:
                subprocess.run(["patch", "--batch", "--fuzz=0", "-p1", "-d", stage],
                               stdin=changes, check=True)
        (stage / marker).write_text(stamp)
        stage.rename(destination)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("source", choices=["llama", "gcc", "speexdsp"])
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    try:
        prepare(args.cache.resolve(), args.source, args.destination.resolve())
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
