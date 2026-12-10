#!/usr/bin/env python3
"""Acquire or verify source archives for the native ports."""
import argparse
import hashlib
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

PORTS = Path(__file__).resolve().parent


def acquire(cache, name, manifest=PORTS / "sources.tsv"):
    sources = {}
    for line in manifest.read_text().splitlines():
        if line and not line.startswith("#"):
            key, filename, url, digest, _notices = line.split("\t")
            sources[key] = (filename, url, digest)
    filename, url, expected = sources[name]
    cache.mkdir(parents=True, exist_ok=True)
    archive = cache / filename

    def verify(path):
        with path.open("rb") as source:
            actual = hashlib.file_digest(source, "sha256").hexdigest()
        if actual != expected:
            raise ValueError(f"SHA-256 mismatch for {path}: {actual}")

    if archive.exists():
        verify(archive)
    else:
        with TemporaryDirectory(dir=cache) as staging:
            candidate = Path(staging) / filename
            subprocess.run(["curl", "--fail", "--location", "--silent", "--show-error",
                            "--retry", "2", "--output", candidate, url], check=True)
            verify(candidate)
            candidate.replace(archive)
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("sources", nargs="+")
    args = parser.parse_args()
    try:
        for name in args.sources:
            print(acquire(args.cache.resolve(), name))
    except (KeyError, ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
