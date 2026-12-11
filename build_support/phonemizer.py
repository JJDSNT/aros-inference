"""Build the isolated GPL Piper-compatible phonemizer and its voice data."""

import shutil
import subprocess
from pathlib import Path

from prepare import prepare

ROOT = Path(__file__).resolve().parent.parent
PORT = ROOT / "ports/espeak-ng"
INPUTS = [Path(__file__), ROOT / "apps/piper-phonemize.c",
          PORT / "aros.patch", PORT / "sources.tsv"]


def build_phonemizer(work, cache, prefix, jobs, env):
    espeak = prepare(cache, "espeak-ng", work / "espeak-ng", manifest=PORT / "sources.tsv")
    unicode = prepare(cache, "utf8proc", work / "utf8proc", manifest=PORT / "sources.tsv")
    host, guest = work / "host", work / "guest"
    flags = ["-Wa,-mrelax-relocations=no"]
    features = ("ASYNC", "MBROLA", "LIBSONIC", "LIBPCAUDIO", "KLATT", "SPEECHPLAYER")

    def run(*args):
        subprocess.run(args, check=True, env=env)

    for output, target, toolchain in (
            (host, "data", []),
            (guest, "espeak-ng", ["-DCMAKE_SYSTEM_NAME=Generic", "-DESPEAK_AROS_STATIC=ON",
                                 "-DCMAKE_POSITION_INDEPENDENT_CODE=OFF",
                                 f"-DCMAKE_C_COMPILER={prefix}-gcc",
                                 f"-DCMAKE_C_FLAGS={flags[0]}"])):
        run("cmake", "-S", espeak, "-B", output, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
            "-DENABLE_TESTS=OFF", "-DEXTRA_cmn=ON", "-DEXTRA_ru=ON",
            *(f"-DUSE_{feature}=OFF" for feature in features), *toolchain)
        run("cmake", "--build", output, "--target", target, "--parallel", str(jobs))

    stage = work / "stage"
    run(f"{prefix}-gcc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
        "-DUTF8PROC_STATIC", "-I", unicode, "-I", espeak / "src/include",
        ROOT / "apps/piper-phonemize.c", unicode / "utf8proc.c",
        guest / "src/libespeak-ng/libespeak-ng.a", guest / "src/ucd-tools/libucd.a",
        "-lm", "-o", stage / "C/piper-phonemize")
    shutil.copytree(host / "espeak-ng-data", stage / "Voice/espeak-ng-data", dirs_exist_ok=True)
    notices = stage / "Voice/licenses"
    notices.mkdir(exist_ok=True)
    for license in espeak.glob("COPYING*"):
        shutil.copy2(license, notices / f"espeak-ng-{license.name}")
    shutil.copy2(unicode / "LICENSE.md", notices / "utf8proc-LICENSE.md")
