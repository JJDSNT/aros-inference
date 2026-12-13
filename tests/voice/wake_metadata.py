"""Write the wake-word descriptor that accompanies an IFG1 wake model.

    python wake_metadata.py UPSTREAM_METADATA.json OUTPUT.json --phrase "Ei, KITTY!" \
        --language pt-BR [--threshold 0.8] [--windows 2] [--source TEXT] [--license TEXT]

The descriptor is deliberately small and flat (one level, strings and
numbers): the worker reads it without a JSON library, and a future model
catalogue can carry the same fields. It states what the recognizer needs
to use the model (feature contract, wake output, decision policy) and what
a person needs to know about it (phrase, language, provenance). The model
file stays the only source of weights; the phrase is a property of the
model, never of the application.
"""
import argparse
import json
from pathlib import Path

# The frontend implemented by src/voice/mfcc.c, named so a model trained
# for other features is refused instead of misread.
FRONTEND = "mfcc10-44100-1s-v1"
CONTRACT = {"sample_rate": 44100, "samples": 44100, "frame_step": 882, "fft_length": 1024,
            "num_mels": 40, "num_mfcc": 10, "mel_low_hz": 20.0, "mel_high_hz": 8000.0}
NORM = {"mode": "peak", "target": 0.9, "floor": 0.001}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("upstream", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--phrase", required=True)
    parser.add_argument("--language", required=True)
    parser.add_argument("--threshold", type=float)
    parser.add_argument("--windows", type=int, default=2)
    parser.add_argument("--source", default="")
    parser.add_argument("--license", default="")
    args = parser.parse_args()
    upstream = json.loads(args.upstream.read_text())
    audio = upstream["audio"]
    for key, value in CONTRACT.items():
        if audio.get(key) != value:
            raise ValueError(f"Feature contract differs at {key}: {audio.get(key)!r} != {value!r}")
    if upstream.get("input_norm") != NORM or upstream["tflite_io"]["input_shape"] != [1, 49, 10, 1]:
        raise ValueError("Input normalization or shape differs from the supported frontend")
    threshold = upstream["suggested_threshold"] if args.threshold is None else args.threshold
    if not 0 < threshold <= 1 or not 1 <= args.windows <= 10:
        raise ValueError("Threshold or windows out of range")
    for text in (args.phrase, args.language, args.source, args.license):
        if any(char in text for char in '"\\\n'):
            raise ValueError("Descriptor strings must not contain quotes, backslashes or newlines")
    descriptor = {"format": "aros-wake-1", "phrase": args.phrase, "language": args.language,
                  "frontend": FRONTEND, "positive_index": upstream["positive_class_index"],
                  "threshold": threshold, "windows": args.windows,
                  "source": args.source, "license": args.license}
    args.output.write_text(json.dumps(descriptor, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"{args.output.name}: {descriptor['phrase']} ({descriptor['language']}) threshold={threshold}")


if __name__ == "__main__":
    main()
