"""Hosted test guests composed from shared read-only layers (ISSUE-0030).

A guest is an overlay of the reference image of the SDK pair (read-only,
never written), an inputs layer holding the files a check adds (hard links
to stages and fixtures, so a 1 GB model costs no space), and a writable
upper layer of the run's own. The guest's writes go to the upper layer
only; nothing reaches the image or a linked file. A guest that writes to an
input gets its own copy in the upper layer.

The harness runs in a private user and mount namespace, entered by
enter_namespace() at start, with the user's own uid: the mounts disappear
when the run ends, however it ends. When the namespace or overlayfs is not
available, the guest falls back to a full copy, and says so.

At the end of the run, the overlay is unmounted, guest-layers.json records
each layer (the image path and pair, each input's source, size and
SHA-256), the inputs layer is removed and `guest` becomes a link to the
upper layer, which holds everything the run wrote. INFERENCE_KEEP_GUEST=1
also keeps a full copy of the composed guest in full-guest/ for diagnosis;
it expires after INFERENCE_KEEP_GUEST_DAYS (default 7).
"""
import atexit
import ctypes
import datetime
import fcntl
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

NAMESPACE = "INFERENCE_GUEST_NAMESPACE"
_libc = ctypes.CDLL(None, use_errno=True)
_owned = []


def _gib(value):
    return int(value) << 30


def check_space(build):
    """Refuse to start below the free-space floors (aros-sdk POLICY section 6)."""
    floors = [(Path(build), _gib(os.environ.get("AROS_DISK_MIN_GIB", 50)))]
    # The WSL disk is a file on a Windows volume; when that volume is full,
    # WSL fails even with free space inside.
    host = Path(os.environ.get("AROS_HOST_VOLUME", "/mnt/c"))
    if host.is_dir():
        floors.append((host, _gib(os.environ.get("AROS_HOST_MIN_GIB", 20))))
    floors[0][0].mkdir(parents=True, exist_ok=True)
    for path, floor in floors:
        free = shutil.disk_usage(path).free
        if free < floor:
            raise ValueError(f"{path} has {free / 2**30:.1f} GiB free, below the {floor >> 30} GiB floor; "
                             "free space first (aros-sdk POLICY section 6)")


def enter_namespace():
    """Re-execute the current program in a private user and mount namespace."""
    if os.environ.get(NAMESPACE) or os.environ.get("INFERENCE_GUEST_COPY") == "1":
        return
    unshare = shutil.which("unshare")
    command = [unshare, "--user", "--map-current-user", "--keep-caps", "--mount", "--propagation", "private"]
    if unshare and subprocess.run([*command, "true"], capture_output=True).returncode == 0:
        os.environ[NAMESPACE] = "1"
        sys.stdout.flush()
        os.execv(unshare, [*command, "--", sys.executable, *sys.orig_argv[1:]])
    os.environ[NAMESPACE] = "unavailable"
    print("Guest layers: no user namespace; guests are full copies", flush=True)


def _mount(state):
    for path in (state["inputs"], state["image"], state["upper"], state["work"]):
        if any(c in path for c in ":,\\"):
            raise ValueError(f"Overlay layer path with ':', ',' or '\\': {path}")
    options = (f"lowerdir={state['inputs']}:{state['image']},upperdir={state['upper']},"
               f"workdir={state['work']},userxattr")
    if _libc.mount(b"overlay", state["merged"].encode(), b"overlay", 0, options.encode()) != 0:
        error = ctypes.get_errno()
        raise OSError(error, f"overlay mount of {state['merged']}: {os.strerror(error)}")


def _umount(state):
    if _libc.umount2(state["merged"].encode(), 0) != 0:
        error = ctypes.get_errno()
        raise OSError(error, f"unmount of {state['merged']}: {os.strerror(error)}")


def _state_file(merged):
    return merged.parent / f".{merged.name}-layers.json"


def _owner(path):
    """The overlay state of the guest containing path, or None."""
    path = Path(os.path.abspath(path))
    for candidate in (path, *path.parents):
        state = _state_file(candidate)
        if state.is_file() and os.path.ismount(candidate):
            return json.loads(state.read_text())
    return None


def make(image, out, name="guest"):
    """A writable guest at out/name composed over the read-only image."""
    image, out = Path(image).resolve(strict=True), Path(out).resolve()
    merged = out / name
    if os.environ.get(NAMESPACE) == "1":
        layers = out / f".{name}-layers"
        state = {"image": str(image), "merged": str(merged), "inputs": str(layers / "inputs"),
                 "work": str(layers / "work"), "upper": str(out / f"{name}-upper"), "sources": {}}
        for key in ("inputs", "work", "upper", "merged"):
            Path(state[key]).mkdir(parents=True)
        lock = open(out / f".{name}.lock", "w")
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            _mount(state)
        except OSError as error:
            shutil.rmtree(layers)
            Path(state["upper"]).rmdir()
            merged.rmdir()
            print(f"Guest layers: {error}; this guest is a full copy", flush=True)
        else:
            _state_file(merged).write_text(json.dumps(state))
            _owned.append((state, lock))
            if len(_owned) == 1:
                atexit.register(finish)
            print(f"Guest layers: {image} + inputs + {state['upper']}", flush=True)
            _test_kernel(merged)
            return merged
    subprocess.run(["cp", "-a", "--reflink=auto", image, merged], check=True)
    print(f"Guest layers: full copy of {image} at {merged}", flush=True)
    _test_kernel(merged)
    return merged


def _test_kernel(guest):
    # The reference image's kernel is used as is. AROS_TEST_KERNEL replaces it
    # only to test another kernel build.
    if kernel := os.environ.get("AROS_TEST_KERNEL"):
        place(kernel, guest / "boot/linux/kernel")
        print(f"Guest kernel SHA-256: {hashlib.sha256((guest / 'boot/linux/kernel').read_bytes()).hexdigest()}",
              flush=True)


def _remove(path):
    if path.is_dir() and not path.is_symlink():
        shutil.rmtree(path)
    elif path.exists() or path.is_symlink():
        path.unlink()


def _link(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        os.link(source, target)
    except OSError:
        shutil.copy2(source, target)


def place(source, destination):
    """Put a read-only input into a guest: shutil.copy2 for a file (into a
    directory when destination is one), shutil.copytree for a directory.
    In a layered guest the input is linked into the inputs layer instead of
    copied, and the guest still cannot change the source."""
    source, destination = Path(source), Path(destination)
    if source.is_dir():
        if destination.exists():
            raise FileExistsError(destination)
    elif destination.is_dir():
        destination = destination / source.name
    state = _owner(destination)
    if state is None:
        if source.is_dir():
            shutil.copytree(source, destination, symlinks=True)
        else:
            shutil.copy2(source, destination)
        return destination
    merged = Path(state["merged"])
    relative = Path(os.path.abspath(destination)).relative_to(merged)
    target, written = Path(state["inputs"]) / relative, Path(state["upper"]) / relative
    _umount(state)
    try:
        _remove(target)
        # A copy or a deletion recorded in the upper layer would hide the input.
        _remove(written)
        if source.is_dir():
            for directory, _, files in os.walk(source):
                for name in files:
                    path = Path(directory) / name
                    _link(path, target / path.relative_to(source))
            target.mkdir(parents=True, exist_ok=True)
        else:
            _link(source, target)
        state["sources"][str(relative)] = str(Path(source).resolve())
        _state_file(merged).write_text(json.dumps(state))
    finally:
        _mount(state)
    return destination


def _digest(path):
    with open(path, "rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def _finish(state, lock):
    merged = Path(state["merged"])
    out = merged.parent
    state = json.loads(_state_file(merged).read_text())
    if os.environ.get("INFERENCE_KEEP_GUEST") == "1":
        days = int(os.environ.get("INFERENCE_KEEP_GUEST_DAYS", 7))
        full = out / f"full-{merged.name}"
        shutil.copytree(merged, full, symlinks=True)
        expiry = datetime.date.today() + datetime.timedelta(days=days)
        (out / f"full-{merged.name}.expires").write_text(f"{expiry.isoformat()}\n")
        print(f"Full guest kept for diagnosis until {expiry}: {full}", flush=True)
    _umount(state)
    inputs = Path(state["inputs"])
    files = sorted(p for p in inputs.rglob("*") if p.is_file())
    record = {"image": state["image"], "pair": str(Path(state["image"]).parent.name),
              "upper": Path(state["upper"]).name,
              "inputs": [{"path": str(p.relative_to(inputs)), "size": p.stat().st_size, "sha256": _digest(p),
                          "source": next((s for r, s in state["sources"].items()
                                          if Path(r) == p.relative_to(inputs) or
                                          Path(r) in p.relative_to(inputs).parents), None)}
                         for p in files]}
    (out / f"{merged.name}-layers.json").write_text(json.dumps(record, indent=1) + "\n")
    layers = inputs.parent
    for path in layers.rglob("*"):
        if path.is_dir() and not path.is_symlink():
            path.chmod(0o700)
    shutil.rmtree(layers)
    _state_file(merged).unlink()
    merged.rmdir()
    merged.symlink_to(Path(state["upper"]).name)
    lock.close()
    (out / f".{merged.name}.lock").unlink(missing_ok=True)


def finish():
    """Finish every guest this process made (also run at exit)."""
    while _owned:
        state, lock = _owned.pop()
        try:
            _finish(state, lock)
        except OSError as error:
            print(f"Guest layers: cleanup of {state['merged']} failed: {error}", file=sys.stderr, flush=True)


def prune(checks):
    """Remove kept full guests whose retention expired and the layers of runs
    that died before cleaning up (their lock is free)."""
    checks = Path(checks)
    if not checks.is_dir():
        return
    today = datetime.date.today()
    for expiry in checks.glob("*/full-*.expires"):
        try:
            expired = datetime.date.fromisoformat(expiry.read_text().strip()) < today
        except ValueError:
            continue
        if expired:
            full = expiry.with_suffix("")
            if full.is_dir():
                shutil.rmtree(full)
            expiry.unlink()
            print(f"Expired full guest removed: {full}", flush=True)
    for lock_path in checks.glob("*/.*.lock"):
        with open(lock_path, "w") as lock:
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                continue
            name = lock_path.name[1:-len(".lock")]
            layers = lock_path.parent / f".{name}-layers"
            if layers.is_dir():
                for path in layers.rglob("*"):
                    if path.is_dir() and not path.is_symlink():
                        path.chmod(0o700)
                shutil.rmtree(layers)
                print(f"Layers of an interrupted run removed: {layers}", flush=True)
        lock_path.unlink()
