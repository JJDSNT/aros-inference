#!/usr/bin/env python3
"""Self-test of tests/guest.py on a small fake image, without AROS (ISSUE-0030).

Checks that a layered guest sees the image and the placed inputs, that the
guest's writes and deletions reach only its upper layer, that the image and
the linked sources never change, that a placed input costs no copy, and
that the run leaves only its upper layer, the layer record and, on request,
a full guest with an expiry.
"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import guest as guest_layers  # noqa: E402


def check(condition, message):
    if not condition:
        raise SystemExit(f"FAIL {message}")
    print(f"ok {message}", flush=True)


def child(base):
    image, fixture, out = base / "image", base / "fixture.gguf", base / "out"
    g = guest_layers.make(image, out)
    check(os.path.ismount(g), "the guest is an overlay mount")
    check((g / "S/Startup-Sequence").read_text() == "boot\n", "the guest sees the image")
    guest_layers.place(fixture, g / "dialogue.gguf")
    check((g / "dialogue.gguf").read_bytes() == fixture.read_bytes(), "the guest sees a placed input")
    check(os.stat(fixture).st_nlink == 2, "a placed input is a link, not a copy")
    guest_layers.place(base / "voice", g / "Voice")
    check((g / "Voice/faber.map").read_text() == "map\n", "a placed directory is visible")
    config = g / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + "memory 320\n")
    (g / "run.log").write_text("PASS\n")
    (g / "S/Startup-Sequence").unlink()
    with open(g / "dialogue.gguf", "ab") as model:
        model.write(b"guest write")
    check(fixture.read_bytes() == b"model", "a guest write to an input leaves the source unchanged")
    guest_layers.place(fixture, g / "C")
    check((g / "C/fixture.gguf").exists(), "placing into a directory keeps the source name")
    check(not (image / "run.log").exists() and (image / "S/Startup-Sequence").exists() and
          (image / "boot/linux/AROSBootstrap.conf").read_text() == "kernel\n",
          "the image is unchanged")


def main():
    with tempfile.TemporaryDirectory(prefix="guest-selftest-") as directory:
        base = Path(directory)
        for path, text in (("image/S/Startup-Sequence", "boot\n"),
                           ("image/boot/linux/AROSBootstrap.conf", "kernel\n"), ("image/C/.keep", ""),
                           ("voice/faber.map", "map\n")):
            (base / path).parent.mkdir(parents=True, exist_ok=True)
            (base / path).write_text(text)
        (base / "fixture.gguf").write_bytes(b"model")
        environment = dict(os.environ, INFERENCE_KEEP_GUEST="1")
        environment.pop(guest_layers.NAMESPACE, None)
        result = subprocess.run([sys.executable, __file__, "--child", directory], env=environment)
        check(result.returncode == 0, "the run inside the namespace passed")
        out = base / "out"
        check((out / "guest").is_symlink() and os.readlink(out / "guest") == "guest-upper",
              "after the run, guest links to the upper layer")
        upper = out / "guest-upper"
        check((upper / "run.log").read_text() == "PASS\n", "the guest's own files stay as evidence")
        check((upper / "boot/linux/AROSBootstrap.conf").read_text() == "kernel\nmemory 320\n",
              "a changed image file stays in the upper layer")
        check(not (upper / "Voice").exists(), "the upper layer holds no placed input it did not write")
        record = json.loads((out / "guest-layers.json").read_text())
        inputs = {item["path"]: item for item in record["inputs"]}
        check(inputs["dialogue.gguf"]["sha256"] == hashlib.sha256(b"model").hexdigest()
              and inputs["dialogue.gguf"]["source"] == str(base / "fixture.gguf"),
              "the layer record names each input and its source")
        check(not (out / ".guest-layers").exists() and os.stat(base / "fixture.gguf").st_nlink == 1,
              "the inputs layer is gone and holds no link to the sources")
        check((out / "full-guest/dialogue.gguf").exists() and (out / "full-guest.expires").is_file(),
              "INFERENCE_KEEP_GUEST keeps a full guest with an expiry")
        (out / "full-guest.expires").write_text("2000-01-01\n")
        guest_layers.prune(base)
        check(not (out / "full-guest").exists(), "an expired full guest is pruned")
    print("PASS guest layers", flush=True)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--child"]:
        guest_layers.enter_namespace()
        child(Path(sys.argv[2]))
    else:
        main()
