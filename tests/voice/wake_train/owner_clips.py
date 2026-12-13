"""Turn recorded sessions into trainer clips or validation sets.

    python owner_clips.py train SESSION_DIR DATASETS_DIR LABEL
    python owner_clips.py validate SESSION_DIR OUTDIR

train: wake takes become positives (repeated with pitch/tempo variation so
one voice does not dominate less than its share, see --copies) and the
read sentences become negative clips (1.2 s windows), all under the
trainer's train split only.
validate: wake takes are trimmed and placed in 1 s clips (wake/), and the
sentences cut into 1 s windows (speech/), for host scoring and for 16 kHz
AROS replay. Validation sessions never enter training.
"""
import argparse
import random
from pathlib import Path

import librosa
import numpy as np
import soundfile as sf

RATE = 44100


def takes(folder):
    for path in sorted(folder.glob("*.wav")):
        audio, rate = sf.read(path, dtype="float32")
        if rate != RATE:
            audio = librosa.resample(audio, orig_sr=rate, target_sr=RATE)
        yield path.stem, audio


def word(audio):
    """The spoken part, or None for a silent take."""
    trimmed, _ = librosa.effects.trim(audio, top_db=25)
    if trimmed.size < RATE // 5 or np.max(np.abs(trimmed)) < 0.01:
        return None
    return trimmed[: int(0.95 * RATE)]


def placed(spoken, lead, total):
    clip = np.zeros(total, np.float32)
    clip[lead:lead + spoken.size] = spoken[: total - lead]
    return clip * (0.94 / (np.max(np.abs(clip)) + 1e-9))


def windows(audio, size, hop):
    for start in range(0, max(1, audio.size - size + 1), hop):
        piece = audio[start:start + size]
        if piece.size == size and np.sqrt(np.mean(piece ** 2)) > 0.003:
            yield piece


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=["train", "validate"])
    parser.add_argument("session", type=Path)
    parser.add_argument("target", type=Path)
    parser.add_argument("label", nargs="?")
    parser.add_argument("--copies", type=int, default=8)
    parser.add_argument("--seed", type=int, default=7)
    args = parser.parse_args()
    rng = random.Random(args.seed)
    name = args.session.name
    if args.mode == "train":
        positive = args.target / "tts" / args.label / "positive" / "train"
        negative = args.target / "tts" / args.label / "negative" / "train"
        positive.mkdir(parents=True, exist_ok=True)
        negative.mkdir(parents=True, exist_ok=True)
        count = 0
        for stem, audio in takes(args.session / "wake"):
            spoken = word(audio)
            if spoken is None:
                continue
            for copy in range(args.copies):
                varied = spoken
                if copy:
                    varied = librosa.effects.pitch_shift(varied, sr=RATE, n_steps=rng.uniform(-3, 3))
                    varied = librosa.effects.time_stretch(varied, rate=rng.uniform(0.9, 1.12))[: int(0.95 * RATE)]
                lead = int(min(rng.uniform(0.03, 0.3) * RATE, 0.95 * RATE - varied.size))
                clip = placed(varied, max(0, lead), int(rng.uniform(1.05, 1.4) * RATE))
                sf.write(positive / f"owner-{name}-{stem}-{copy}.wav", clip, RATE, subtype="PCM_16")
                count += 1
        speech = 0
        for stem, audio in takes(args.session / "speech"):
            for index, piece in enumerate(windows(audio, int(1.2 * RATE), int(0.6 * RATE))):
                sf.write(negative / f"owner-{name}-{stem}-{index}.wav", piece, RATE, subtype="PCM_16")
                speech += 1
        print(f"{name}: {count} positive clips, {speech} negative clips (train only)")
    else:
        (args.target / "wake").mkdir(parents=True, exist_ok=True)
        (args.target / "speech").mkdir(parents=True, exist_ok=True)
        count = speech = 0
        for stem, audio in takes(args.session / "wake"):
            spoken = word(audio)
            if spoken is None:
                continue
            lead = (RATE - spoken.size) // 2 if spoken.size < RATE else 0
            sf.write(args.target / "wake" / f"{name}-{stem}.wav", placed(spoken, lead, RATE), RATE,
                     subtype="PCM_16")
            count += 1
        for stem, audio in takes(args.session / "speech"):
            for index, piece in enumerate(windows(audio, RATE, RATE // 2)):
                sf.write(args.target / "speech" / f"{name}-{stem}-{index}.wav", piece, RATE, subtype="PCM_16")
                speech += 1
        print(f"{name}: {count} wake clips, {speech} speech windows for validation")


if __name__ == "__main__":
    main()
