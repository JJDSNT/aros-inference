"""Fixed negative speech cohort and synthetic near-phrase controls."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

import numpy as np
import pyarrow.parquet as pq

from kws_fixture import mfcc, speech

COUNT = 44100
HOP = 4410
THRESHOLD = 0.5


def feature_cases(parquet):
    rng = np.random.default_rng(30)
    batch = next(pq.ParquetFile(parquet).iter_batches(batch_size=20, columns=["audio", "text", "speaker_id"]))
    speakers = set()
    for row in batch.to_pylist():
        if "HEY ASSISTANT" in row["text"].upper():
            raise ValueError("wake phrase in the negative cohort")
        speakers.add(row["speaker_id"])
        result = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", "pipe:0", "-f", "s16le", "-ac", "1",
             "-ar", "44100", "pipe:1"],
            input=row["audio"]["bytes"], stdout=subprocess.PIPE, check=True,
        )
        pcm = np.frombuffer(result.stdout, dtype="<i2").astype(np.float32) / 32768
        for start in range(0, len(pcm) - COUNT + 1, HOP):
            window = pcm[start:start + COUNT]
            yield "speech", window
            sigma = np.sqrt(np.mean(window**2) / 10)
            mixed = window + rng.normal(0, sigma, COUNT)
            yield "speech-noise-10db", np.clip(mixed, -1, 1)
    print(f"speech_clips={batch.num_rows} speakers={len(speakers)} hop_ms=100")
    for phrase in ("Hey assistant", "Hey assistance", "Hey a sister", "The assistant is here"):
        yield phrase, speech(phrase.encode("ascii"), COUNT, COUNT)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("parquet", "metadata", "model", "probe", "work"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    with args.parquet.open("rb") as stream:
        print(f"corpus_sha256={hashlib.file_digest(stream, 'sha256').hexdigest()}")
    metadata = json.loads(args.metadata.read_text())
    info = metadata["tflite_io"]
    scale, zero = info["input_scale"], info["input_zero_point"]
    args.work.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=args.work) as scratch:
        names, files = [], []
        for label, pcm in feature_cases(args.parquet):
            feature = mfcc(pcm, metadata["audio"], metadata["input_norm"])
            quantized = np.clip(np.rint(feature / scale) + zero, -128, 127)
            path = Path(scratch) / f"{len(files)}.f32"
            path.write_bytes(((quantized - zero) * scale).transpose(0, 3, 1, 2).astype("<f4").tobytes())
            files.append(str(path))
            names.append(label)
        values = subprocess.check_output([str(args.probe.resolve()), str(args.model), *files], text=True)
        stats = {}
        for label, line in zip(names, values.splitlines(), strict=True):
            score = float(line.split()[metadata["positive_class_index"]])
            stats.setdefault(label, []).append(score)
        for label, scores in stats.items():
            print(f"{label!r}: windows={len(scores)} triggers={sum(s >= THRESHOLD for s in scores)} max={max(scores):.6f}")


if __name__ == "__main__":
    main()
