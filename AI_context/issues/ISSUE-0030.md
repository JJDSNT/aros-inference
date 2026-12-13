# ISSUE-0030 — Test guests without per-run copies; collection of superseded builds

Status: opened 2026-12-13 at the owner's request, with priority, after the
workstation ran out of disk. Implemented on branch `issue-0030-test-storage`;
the hosted AROS regression on layered guests is pending (see "Pending").
Related: [ISSUE-0026](ISSUE-0026.md) (build caches; its question of how old
trees are pruned is answered here for the current keys).

## Finding

- `make_guest()` in `tests/hosted.py` ran `cp -a --reflink=auto` of the
  whole reference guest for every check, and the checks then copied the
  model (up to 1.1 GB), the stages and the fixtures into it. ext4 has no
  reflink, so every copy was physical. Nothing removed them:
  `.inference-build/work/checks/` held 250 runs and 292.6 GiB, of which
  about 277 GiB were guest copies (524 MB of image plus the model per
  run). The checks' own evidence outside the guests was 15.4 GiB.
- `build_support/driver.py` names each work directory after a content
  key and never removes a superseded key: 137 of 155 directories
  (13.2 GiB) were neither published nor reachable.
- With other projects, the WSL disk filled, and the Windows volume that
  holds it (a non-sparse VHDX) reached 100%, which made WSL unstable.
  Copies keep the source's mtime, so a search by modification time did
  not reveal the growth.

The superseded directories and the checks were removed on 2026-12-13
(build output, removable by `make clean`); 323 GiB were freed inside WSL.

## Change

- **Layered guests** (`tests/guest.py`). A check's guest is an overlay of
  the pair's reference image (read-only), an inputs layer and an upper
  layer of the run's own. The harness re-executes itself in a private user
  and mount namespace with the user's own uid (`unshare --user
  --map-current-user --keep-caps --mount`) and mounts with `mount(2)`; no
  root is involved and the mounts vanish with the run, however it ends.
- **`place()` replaces the copies into the guest** (`shutil.copy2` and
  `copytree`: 70 in `tests/hosted.py`, 5 in `scripts/verify-e1.py`, 7 in
  `tests/voice/kitty_session.py`). It hard-links the input into the inputs
  layer and remounts, so a model costs no space. A guest that writes to
  an input gets its own copy in the upper layer; the source never changes.
- **What a run keeps:** its logs, the upper layer (`guest-upper/`, exactly
  what the guest and the harness wrote: AROS logs, the edited
  `AROSBootstrap.conf`, compiled clients), and `guest-layers.json` with the
  image, the pair and each input's source, size and SHA-256. `guest`
  becomes a link to `guest-upper`, so `out/guest/<log>` still resolves.
- **Full guests only on request:** `INFERENCE_KEEP_GUEST=1` also copies
  the composed guest to `full-guest/`, which expires after
  `INFERENCE_KEEP_GUEST_DAYS` (7). Each run prunes expired full guests
  and the layers of runs that died before cleaning up.
  `tests/voice/acoustic_duplex.py` now starts from a kept full guest.
- **Free-space floors:** every check refuses to start below 50 GiB free on
  the build filesystem or 20 GiB on the Windows volume holding the WSL disk
  (`AROS_DISK_MIN_GIB`, `AROS_HOST_MIN_GIB`, `AROS_HOST_VOLUME`), as in
  aros-sdk POLICY section 6.
- **Collection of superseded builds:** after each build target, the driver
  removes keyed work directories that hold no published stage, were not
  used by that build, are not the target of an alias, and are not among
  the two most recently used of their family. The incremental ONNX
  Runtime tree is therefore kept.
- Without a user namespace or overlayfs, guests fall back to full copies
  and the run says so. `INFERENCE_GUEST_COPY=1` forces that mode.

Independence and reproducibility: each run has its own upper layer and
nothing it writes reaches a shared layer; the image is immutable (central
pair) and the inputs are content-keyed stages and hashed fixtures, recorded
in `guest-layers.json`.

## Evidence

- `make check-test-storage`: `tests/guest_selftest.py` (17 controls on a
  small fake image: visibility of image and inputs, writes and deletions
  only in the upper layer, unchanged image and sources, inputs linked not
  copied, record, full guest and its expiry) and
  `tests/collect_selftest.py` (published, used, aliased and recent
  directories kept; superseded ones removed, at both levels). Both pass,
  2026-12-13.
- Probes on the WSL 6.18 kernel: unprivileged overlay with `userxattr`,
  remount over the same upper layer, whiteouts for deleted image files.

## Pending

- One hosted regression per guest kind on layered guests (core with
  verify-e1, language, a spoken check with AHI, the TAP-networked checks),
  compared with the copy mode (`INFERENCE_GUEST_COPY=1`). Blocked until the
  Windows volume has room: the floors refuse every check today (C: at
  0.4 GB free; the VHDX must be made sparse or compacted first).
