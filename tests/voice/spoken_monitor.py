"""Check AHI completion and two separated playback bursts on the Pulse monitor."""
from pathlib import Path
import re
import sys

import numpy as np

out = Path(sys.argv[1])
log = (out / "guest/dialogue.log").read_text()
writes = re.findall(r"^ahi_playback=0 bytes=([1-9][0-9]*)\b", log, re.M)
if len(writes) != 2:
    raise ValueError("Expected two completed AHI writes")
audio = np.fromfile(out / "monitor.pcm", dtype="<i2").astype(float)
blocks = len(audio) // 441
active = np.flatnonzero(np.sqrt(np.mean(audio[:blocks * 441].reshape(-1, 441) ** 2, axis=1)) > 150)
if not len(active):
    raise ValueError("Silent Pulse monitor")
groups = np.split(active, np.flatnonzero(np.diff(active) > 100) + 1)
groups = [group for group in groups if len(group) >= 10]
if len(groups) != 2:
    raise ValueError(f"Expected two distinct playback bursts, got {len(groups)}")
for index, (group, size) in enumerate(zip(groups, writes), 1):
    observed = (group[-1] - group[0] + 1) / 50
    expected = int(size) / 44100
    if not 0.25 * expected <= observed <= expected + 1:
        raise ValueError(f"Playback {index} duration mismatch: {observed:.3f} vs {expected:.3f}")
    print(f"turn={index} monitor_active_span_seconds={observed:.3f} submitted_seconds={expected:.3f}")
