"""Record wake-phrase takes and ordinary speech from the host microphone.

    python record.py OUTDIR SESSION [--takes 25] [--speech 6] [--source RDPSource]

Prompts on the terminal and records each take with parec (PulseAudio) at
44.1 kHz mono into OUTDIR/SESSION/{wake,speech}/. Sessions are the unit
of the train/validation split: a whole session is either used for
training or kept for validation, never both, so validation measures
takes the model has not heard.

Personal recordings stay local in .voice-work/ (ignored by Git): never
commit, publish or share them.
"""
import argparse
import subprocess
import sys
import time
import wave
from pathlib import Path

RATE = 44100

WAKE_PROMPTS = [
    "normal", "normal", "a bit faster", "a bit slower", "louder", "softer",
    "as a question", "tired", "cheerful", "from a bit farther away",
]

# Short sentences for negatives: everyday speech, including words close to
# the phrase. Read naturally.
SPEECH_PROMPTS = [
    "Ei, tudo bem com você? Hoje o dia está bonito.",
    "E aí, vamos almoçar? Eu queria um pastel e um café.",
    "A Kátia ligou mais cedo, ela disse que chega às oito.",
    "Aqui em casa a internet está lenta, quase não funciona.",
    "Pode repetir, por favor? Eu não entendi direito.",
    "Ontem eu fui ao mercado e comprei biscoito, queijo e frutas.",
    "Meu gato se chama Kiko e dorme o dia inteiro no sofá.",
    "Quinta-feira tem reunião às nove, não esquece.",
]


def record(path, seconds, source):
    raw = subprocess.run(["timeout", str(seconds), "parec", "--device", source, "--raw", "--format=s16le",
                          f"--rate={RATE}", "--channels=1"], capture_output=True).stdout
    with wave.open(str(path), "wb") as out:
        out.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        out.writeframes(raw)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("outdir", type=Path)
    parser.add_argument("session")
    parser.add_argument("--takes", type=int, default=25)
    parser.add_argument("--speech", type=int, default=len(SPEECH_PROMPTS))
    parser.add_argument("--source", default="RDPSource")
    args = parser.parse_args()
    base = args.outdir / args.session
    (base / "wake").mkdir(parents=True, exist_ok=True)
    (base / "speech").mkdir(parents=True, exist_ok=True)
    print("Each take records for 2.5 seconds after the prompt. Ctrl-C stops.\n")
    for take in range(1, args.takes + 1):
        style = WAKE_PROMPTS[(take - 1) % len(WAKE_PROMPTS)]
        input(f"[{take}/{args.takes}] Press Enter, then say  'Ei, KITTY!'  ({style}) ")
        record(base / "wake" / f"wake-{take:02d}.wav", 2.5, args.source)
    print("\nNow read each sentence naturally (8 seconds each).\n")
    for index, sentence in enumerate(SPEECH_PROMPTS[: args.speech], 1):
        input(f"[{index}/{args.speech}] Press Enter, then read:  {sentence} ")
        record(base / "speech" / f"speech-{index:02d}.wav", 8, args.source)
    print(f"\nSaved in {base}")


if __name__ == "__main__":
    sys.exit(main())
