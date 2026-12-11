#!/usr/bin/env python3
"""Build the fixed and floating point static SpeexDSP archives and replay probes."""
import argparse
import os
import subprocess
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ports"))

from prepare import ROOT, prepare


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("pair", type=Path)
    parser.add_argument("work", type=Path)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    work = args.work.resolve()
    prefix = args.pair.resolve(strict=True) / "bin/x86_64-aros"
    cc = str(prefix) + "-gcc"
    flags = ["-O2", "-fstack-usage", "-Wa,-mrelax-relocations=no"]
    for variant in ("float", "fixed"):
        source = prepare(args.cache.resolve(), "speexdsp", work / variant / "source")
        build = source.parent / "build"
        build.mkdir(exist_ok=True)
        tools = {name.upper(): f"{prefix}-{name}" for name in ("ar", "nm", "ranlib", "strip")}
        env = dict(os.environ, **tools, CC=cc, CFLAGS=" ".join(flags))
        options = ["--enable-fixed-point"] if variant == "fixed" else ["--disable-fixed-point"]
        subprocess.run([source / "configure", "--host=x86_64-aros", "--disable-shared",
                        "--enable-static", "--disable-examples", *options],
                       cwd=build, env=env, check=True)
        subprocess.run(["make", "-j", str(args.jobs)], cwd=build, check=True)
        subprocess.run([cc, "-std=gnu11", *flags, "-I", ROOT / "src/voice",
                        "-I", build / "include/speex", "-I", source / "include",
                        ROOT / "tests/voice/aec_native.c", ROOT / "src/voice/speex_aec.c",
                        build / "libspeexdsp/.libs/libspeexdsp.a", "-lm",
                        "-o", work / f"aec-speex-{variant}"], cwd=build, check=True)

        subprocess.run([cc, "-std=gnu11", *flags, "-Wall", "-Wextra", "-Werror",
                        "-I", ROOT / "src/voice", "-I", build / "include/speex",
                        "-I", source / "include", ROOT / "tests/voice/full_duplex_native.c",
                        ROOT / "tests/voice/ahi_pcm_input.c",
                        *(ROOT / f"src/voice/{name}.c" for name in ("speex_aec", "energy_vad", "endpoint")),
                        build / "libspeexdsp/.libs/libspeexdsp.a", "-lm",
                        "-o", work / f"duplex-speex-{variant}"], cwd=build, check=True)


if __name__ == "__main__":
    main()
