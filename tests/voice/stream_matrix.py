"""Compare streaming speech policies (TB4) over the same replies.

Usage: python3 tests/voice/stream_matrix.py NAME=LOG [NAME=LOG ...]

Each LOG is one KITTY or worker run with the same typed turns, under one
policy (ENV: VoiceStreaming, VoiceFirstSegment, VoicePlaybackLead). For each
turn it reports separately:
  first audio  time from the command to the first audio handed to AHI
  generation   time from the command to the end of generation
  end          time from the command to the end of playback (total duration)
  audio        seconds of speech played
  gap          playback wall time beyond the audio played (pauses + device latency)
  chunks/under chunks played and underruns (a chunk starting after silence)
The reply class (short, medium, long) is by the reply's length in characters.
"""
import re
import sys


def classify(reply):
    n = len(reply)
    return "short" if n < 60 else "medium" if n < 120 else "long"


def turns(text):
    reply, playback = "", {}
    for line in text.splitlines():
        if line.startswith("reply="):
            reply = line[6:]
        m = re.match(r"ahi_playback=(\S+) (.*)", line)
        if m:
            playback = {k: v for k, v in (f.split("=", 1) for f in m.group(2).split())}
        if line.startswith("latency "):
            fields = dict(f.split("=", 1) for f in line.split()[1:])
            fields.pop("reference")
            marks = {k: float(v) for k, v in fields.items()}
            yield reply, marks, playback
            reply, playback = "", {}


def main():
    rows = []
    for argument in sys.argv[1:]:
        name, path = argument.split("=", 1)
        text = open(path, "rb").read().decode("utf-8", "replace")
        for index, (reply, marks, playback) in enumerate(turns(text), 1):
            audio = float(playback.get("audio_seconds", int(playback.get("bytes", 0)) / 2 / 22050))
            end = marks.get("playback_done")
            first = marks.get("audio_submitted")
            gap = playback.get("gap_seconds")
            if gap is None and end is not None and first is not None:
                gap = f"{max(0.0, end - first - audio):.3f}"
            rows.append((index, classify(reply), len(reply), name, first, marks.get("llm_done"), end,
                         audio, gap, playback.get("chunks", "1"), playback.get("underruns", "0")))
    rows.sort(key=lambda r: (r[0], sys.argv[1:].index(next(a for a in sys.argv[1:] if a.startswith(r[3] + "=")))))
    print(f"{'turn':>4} {'class':6} {'chars':>5} {'policy':14} {'first audio':>11} {'generation':>10} "
          f"{'end':>7} {'audio':>6} {'gap':>6} {'chunks':>6} {'under':>5}")
    fmt = lambda v: f"{v:.2f}" if isinstance(v, float) else "-"
    for i, cls, chars, name, first, done, end, audio, gap, chunks, under in rows:
        print(f"{i:>4} {cls:6} {chars:>5} {name:14} {fmt(first):>11} {fmt(done):>10} {fmt(end):>7} "
              f"{audio:6.2f} {float(gap) if gap else 0:6.2f} {chunks:>6} {under:>5}")


if __name__ == "__main__":
    main()
