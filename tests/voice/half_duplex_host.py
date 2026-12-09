"""A single file-to-file pt-BR turn with explicit STT and TTS selection."""

import argparse
import json
from pathlib import Path
import wave

import numpy as np
import onnxruntime as ort
from piper import PiperVoice
from piper.config import PiperConfig

from jvscribe_host import features, read_symbols, transcribe
from piper_faber_host import synthesize


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stt", required=True, type=Path)
    parser.add_argument("--tokens", required=True, type=Path)
    parser.add_argument("--tts", required=True, type=Path)
    parser.add_argument("--tts-config", required=True, type=Path)
    parser.add_argument("utterance", type=Path)
    parser.add_argument("reply", type=Path)
    args = parser.parse_args()
    if args.reply.exists():
        parser.error("reply destination already exists")

    options = ort.SessionOptions()
    options.intra_op_num_threads = 1
    options.inter_op_num_threads = 1

    recognizer = ort.InferenceSession(str(args.stt), sess_options=options,
                                      providers=["CPUExecutionProvider"])
    transcript, _ = transcribe(recognizer, features(args.utterance), read_symbols(args.tokens))
    del recognizer
    if not transcript:
        print("no final transcript")
        return
    print(f"final_transcript={transcript!r}")

    response = f"Você disse: {transcript}."
    config = PiperConfig.from_dict(json.loads(args.tts_config.read_text(encoding="utf-8")))
    voice = PiperVoice(config=config, session=ort.InferenceSession(
        str(args.tts), sess_options=options, providers=["CPUExecutionProvider"]))
    waveform, _, _, _ = synthesize(voice, response, np.asarray([0.0, 1.0, 0.0], dtype=np.float32))
    pcm = np.rint(np.clip(waveform, -1, 1) * 32767).astype("<i2").tobytes()
    with args.reply.open("xb") as file:
        with wave.open(file, "wb") as output:
            output.setparams((1, 2, config.sample_rate, 0, "NONE", "not compressed"))
            output.writeframes(pcm)
    print(f"reply={response!r} samples={waveform.size} rate={config.sample_rate}")


if __name__ == "__main__":
    main()
