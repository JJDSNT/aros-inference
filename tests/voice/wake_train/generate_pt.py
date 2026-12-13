"""Synthesize the samples for a Brazilian Portuguese wake phrase.

    python generate_pt.py VOICES_DIR DATASETS_DIR LABEL [--positives N] [--near N] [--generic N]
        [--seed 42] [--workers 2]

Writes 44.1 kHz PCM16 clips in the layout of the tiny-keyword-spotting
trainer (DATASETS_DIR/tts/LABEL/{positive,negative}/{train,test} and
DATASETS_DIR/generic_speech/{train,test}); it does not import that GPL
project, only produces data for it.

Speaker diversity is the limit for generalization: the pinned pt_BR Piper
voices are four single male speakers. So positives mix them with the 904
speakers of en_US-libritts_r reading phonetic spellings of the phrase, and
add pitch and tempo variation (wider upwards, towards higher voices). This
does not replace real speakers; validation uses held-out recordings that
never enter training.
"""
import argparse
import random
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import librosa
import numpy as np
import soundfile as sf

from phrases_pt import GENERIC, NEAR_MISS, POSITIVE_EN, POSITIVE_PT

RATE = 44100
PT_VOICES = ["pt_BR-faber-medium", "pt_BR-cadu-medium", "pt_BR-jeff-medium", "pt_BR-edresson-low"]
EN_VOICE = "en_US-libritts_r-medium"
TEST_FRACTION = 0.1


def load(voices_dir, name):
    from piper import PiperVoice
    return PiperVoice.load(str(voices_dir / f"{name}.onnx"))


def synthesize(voice, text, rng, speaker=None):
    from piper import SynthesisConfig
    config = SynthesisConfig(speaker_id=speaker, length_scale=rng.uniform(0.85, 1.25),
                             noise_scale=rng.uniform(0.55, 0.9), noise_w_scale=rng.uniform(0.6, 1.0),
                             normalize_audio=False)
    chunks = list(voice.synthesize(text, syn_config=config))
    if not chunks:
        return None
    audio = np.concatenate([chunk.audio_float_array for chunk in chunks]).astype(np.float32)
    return librosa.resample(audio, orig_sr=voice.config.sample_rate, target_sr=RATE)


def place(audio, rng, positive, pitch):
    """Trim, vary, and place in a 1.05-1.4 s clip; a positive ends before 0.95 s."""
    trimmed, _ = librosa.effects.trim(audio, top_db=30)
    if trimmed.size > RATE // 10:
        audio = trimmed
    if pitch:
        audio = librosa.effects.pitch_shift(audio, sr=RATE, n_steps=pitch)
    if rng.random() < 0.5:
        audio = librosa.effects.time_stretch(audio, rate=rng.uniform(0.9, 1.12))
    if positive:
        limit = int(0.95 * RATE)
        if audio.size > limit:
            audio = librosa.effects.time_stretch(audio, rate=audio.size / limit)[:limit]
        lead = int(min(rng.uniform(0.03, 0.3) * RATE, limit - audio.size))
    else:
        audio = audio[: int(1.5 * RATE)]
        lead = int(rng.uniform(0, 0.12) * RATE)
    total = max(int(rng.uniform(1.05, 1.4) * RATE), lead + min(audio.size, RATE) + RATE // 50)
    clip = np.zeros(total, np.float32)
    count = min(audio.size, total - lead)
    clip[lead:lead + count] = audio[:count]
    return clip * (0.94 / (np.max(np.abs(clip)) + 1e-9))


def plan(kind, count, rng):
    """(voice, speaker, text, pitch) per sample."""
    jobs = []
    for index in range(count):
        if kind == "positive":
            english = index % 2 == 1
            text = rng.choice(POSITIVE_EN if english else POSITIVE_PT) + rng.choice(["!", ".", ",", ""])
        elif kind == "near":
            english = rng.random() < 0.25
            text = rng.choice(NEAR_MISS)
        else:
            english = False
            text = rng.choice(GENERIC)
        if english:
            voice, speaker, pitch = EN_VOICE, rng.randrange(904), rng.uniform(-2, 2)
        else:
            # Male single-speaker voices: shift up more often than down.
            voice, speaker = rng.choice(PT_VOICES), None
            pitch = rng.uniform(-2, 7) if rng.random() < 0.7 else 0.0
        jobs.append((voice, speaker, text, round(pitch, 2), rng.random() < TEST_FRACTION))
    return jobs


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("voices", type=Path)
    parser.add_argument("datasets", type=Path)
    parser.add_argument("label")
    parser.add_argument("--positives", type=int, default=6000)
    parser.add_argument("--near", type=int, default=3000)
    parser.add_argument("--generic", type=int, default=4000)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--workers", type=int, default=2)
    args = parser.parse_args()
    rng = random.Random(args.seed)
    voices = {name: load(args.voices, name) for name in [*PT_VOICES, EN_VOICE]}
    targets = {"positive": args.datasets / "tts" / args.label / "positive",
               "near": args.datasets / "tts" / args.label / "negative",
               "generic": args.datasets / "generic_speech"}
    manifest = (args.datasets / "tts" / args.label).joinpath("manifest_pt.csv")
    manifest.parent.mkdir(parents=True, exist_ok=True)
    with manifest.open("w", encoding="utf-8") as rows:
        rows.write("file,kind,voice,speaker,pitch,text\n")
        for kind, count in (("positive", args.positives), ("near", args.near), ("generic", args.generic)):
            jobs = plan(kind, count, rng)
            seeds = [rng.randrange(1 << 30) for _ in jobs]

            def one(item):
                index, (voice, speaker, text, pitch, test) = item
                local = random.Random(seeds[index])
                audio = synthesize(voices[voice], text, local, speaker)
                if audio is None:
                    return None
                clip = place(audio, local, kind == "positive", pitch)
                folder = targets[kind] / ("test" if test else "train")
                folder.mkdir(parents=True, exist_ok=True)
                path = folder / f"pt-{kind}-{index:05d}.wav"
                sf.write(path, np.clip(clip, -1, 1), RATE, subtype="PCM_16")
                return f"{path.relative_to(args.datasets)},{kind},{voice},{speaker if speaker is not None else ''},{pitch},\"{text}\"\n"

            with ThreadPoolExecutor(max_workers=args.workers) as pool:
                written = 0
                for row in pool.map(one, enumerate(jobs)):
                    if row:
                        rows.write(row)
                        written += 1
            print(f"{kind}: {written}/{count}", flush=True)


if __name__ == "__main__":
    main()
