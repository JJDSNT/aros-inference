"""Measure controlled input and reply spans on the same Pulse sample clock."""
from pathlib import Path
import re
import sys
import wave

import numpy as np

out = Path(sys.argv[1])
audio = np.fromfile(out / "monitor.pcm", dtype="<i2")
frames = audio[:len(audio) // 441 * 441].reshape(-1, 441).astype(np.float32)
active = np.flatnonzero(np.sqrt(np.mean(frames ** 2, axis=1)) > 150)
# A streamed reply may hold pauses between its chunks (an underrun restarts
# playback); the harness answers 3 s after a reply, so pauses under 2.5 s stay
# within the reply and a longer one fails the check.
groups = np.split(active, np.flatnonzero(np.diff(active) > 125) + 1)
groups = [group for group in groups if len(group) >= 10]
if len(groups) != 4:
    raise ValueError(f"Expected two input/reply pairs on the monitor, got {len(groups)} bursts")
log = (out / "guest/dialogue.log").read_text()
writes = re.findall(r"^ahi_playback=0 bytes=([1-9][0-9]*)\b", log, re.M)
walls = [float(w) for w in re.findall(r"^ahi_playback=0 .*playback_wall=([0-9.]+)", log, re.M)]
if len(writes) != 2:
    raise ValueError("Expected two successful AHI writes")
for turn, (source, reply, size) in enumerate(zip(groups[::2], groups[1::2], writes), 1):
    span = (reply[-1] - reply[0] + 1) / 50
    # Streamed playback reports its wall time, pauses included.
    expected = walls[turn - 1] if len(walls) == len(writes) else int(size) / 44100
    if not 0.25 * expected <= span <= expected + 1:
        raise ValueError(f"Unexpected reply duration at turn {turn}")
    print(f"turn={turn} monitor_input_to_reply_seconds={(reply[0] - source[-1]) / 50:.3f} "
          f"monitor_reply_span_seconds={span:.3f}")
    # Keep the observed reply separate from the injected user utterance.
    with wave.open(str(out / f"monitor-reply-{turn}.wav"), "wb") as wav:
        wav.setparams((1, 2, 22050, 0, "NONE", "not compressed"))
        wav.writeframes(audio[reply[0] * 441:(reply[-1] + 1) * 441].tobytes())
