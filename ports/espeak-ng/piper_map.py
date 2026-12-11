#!/usr/bin/env python3
"""Convert Piper model metadata into the native phonemizer map."""
import argparse
import json
from pathlib import Path


def write_map(config, output):
    info = json.loads(config.read_text(encoding="utf-8"))
    voice = info["espeak"]["voice"]
    symbols = info["phoneme_id_map"]
    if (info["phoneme_type"] != "espeak" or not voice or len(voice) > 31 or
            not all(c.isascii() and (c.isalnum() or c in "-_") for c in voice) or
            not 0 < len(symbols) <= 512 or not {"^", "_", "$"} <= symbols.keys()):
        raise ValueError("Unsupported Piper phoneme metadata")
    rows = [f"FPM1 {voice} {len(symbols)}"]
    for symbol, ids in sorted(symbols.items()):
        if (len(symbol) != 1 or not 0 < len(ids) <= 8 or
                any(type(value) is not int or not 0 <= value < info["num_symbols"]
                    for value in ids)):
            raise ValueError(f"Invalid Piper symbol {symbol!r}")
        rows.append(" ".join(map(str, (ord(symbol), len(ids), *ids))))
    output.write_text("\n".join(rows) + "\n", encoding="ascii")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    write_map(args.config, args.output)
