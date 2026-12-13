"""Tabulate the voice worker's per-turn latency lines.

Usage: python3 tests/voice/latency_report.py LOG [LOG ...]

Each turn ends with one line
  latency reference=speech_end|command name=seconds ...
where every time is relative to the end of speech (spoken turns) or the
command's arrival (typed turns). The table shows each stage's duration and
the time from the reference to the audio submitted to AHI. Helper detail
lines in the same turn (STT and Piper setup and inference) are added.
"""
import re
import sys

STAGES = [
    ("vad_hangover", None, None),
    ("capture_close", "speech_end", "capture_closed"),
    ("features", "capture_closed", "features_done"),
    ("stt", "features_done", "transcribed"),
    ("to_llm", "transcribed", "llm_submitted"),
    ("first_token", "llm_submitted", "llm_first_token"),
    ("generation", "llm_first_token", "llm_done"),
    ("to_phonemize", "llm_done", "phonemize_start"),
    ("phonemize", "phonemize_start", "synthesis_start"),
    ("synthesis", "synthesis_start", "synthesis_done"),
    ("to_audio", "synthesis_done", "audio_submitted"),
]


def turns(text):
    detail = {}
    for line in text.splitlines():
        m = re.match(r"vad_endpoint=\S+ vad_hangover_seconds=(\S+)", line)
        if m:
            detail["vad_hangover"] = float(m.group(1))
        m = re.match(r"generated_tokens=(\d+)", line)
        if m:
            detail["tokens"] = int(m.group(1))
        m = re.match(r"setup_wall_seconds=(\S+)", line)
        if m:
            detail.setdefault("setups", []).append(float(m.group(1)))
        m = re.search(r"(?:^|\s)inference_wall_seconds=(\S+)", line)
        if m:
            detail.setdefault("inferences", []).append(float(m.group(1)))
        if line.startswith("latency "):
            fields = dict(f.split("=", 1) for f in line.split()[1:])
            reference = fields.pop("reference")
            marks = {k: float(v) for k, v in fields.items()}
            if reference == "speech_end":
                marks["speech_end"] = 0.0
            yield reference, marks, detail
            detail = {}


def main():
    rows = []
    for path in sys.argv[1:]:
        text = open(path, encoding="latin-1").read()
        rows.extend(turns(text))
    for n, (reference, marks, detail) in enumerate(rows, 1):
        print(f"turn {n} ({reference})")
        for name, start, end in STAGES:
            if name == "vad_hangover":
                if "vad_hangover" in detail:
                    print(f"  {name:<14} {detail['vad_hangover']:7.3f}  (after speech end, inside capture)")
                continue
            if start in marks and end in marks:
                print(f"  {name:<14} {marks[end] - marks[start]:7.3f}")
        if marks.get("phonemize_start", 0) < marks.get("llm_done", 0):
            # Streaming: speech of the first segment overlaps generation.
            order = sorted((v, k) for k, v in marks.items() if k != "command" or reference == "command")
            print("  timeline: " + "  ".join(f"{k}={v:.3f}" for v, k in order))
        if "audio_submitted" in marks:
            print(f"  {'TO AUDIO':<14} {marks['audio_submitted']:7.3f}  from {reference}")
        if "playback_done" in marks and "audio_submitted" in marks:
            print(f"  {'playback':<14} {marks['playback_done'] - marks['audio_submitted']:7.3f}")
        if detail.get("tokens"):
            print(f"  tokens={detail['tokens']}")
        if detail.get("setups"):
            print(f"  helper setup (model load) seconds: {detail['setups']}")
        if detail.get("inferences"):
            print(f"  helper inference seconds: {detail['inferences']}")


if __name__ == "__main__":
    main()
