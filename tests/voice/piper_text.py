"""Compare native UTF-8 to PCM with the pinned Linux Piper reference."""
import json
from pathlib import Path
import sys
import time

import numpy as np
import onnxruntime as ort
from piper import PiperVoice
from piper.config import PiperConfig

from ort_package import package_model
from piper_faber_host import PHRASES

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "ports/espeak-ng"))
from piper_map import write_map

PASSAGES = (*PHRASES, "Olá, Helena! Você mora em Recife? Hoje são 23,5 graus; amanhã, não sei",
            "O software funciona com texto em português: ação, bênção e café.",
            # Replies actually generated in the previously qualified native Qwen run.
            "Olá Helena! É um prazer cumprimentar você.",
            "Seu nome é Helena e você mora em Recife.")


def package(model, config, output):
    package_model(model, output, "piper")
    write_map(config, output / "faber.map")


def prepare(model, config, output):
    package(model, config, output)
    options = ort.SessionOptions()
    options.intra_op_num_threads = options.inter_op_num_threads = 1
    voice = PiperVoice(config=PiperConfig.from_dict(json.loads(config.read_text(encoding="utf-8"))),
                       session=ort.InferenceSession(str(model), sess_options=options,
                                                    providers=["CPUExecutionProvider"]))
    counts = []
    scales = np.array([0, 1, 0], dtype="<f4")
    for passage, text in enumerate(PASSAGES, 1):
        (output / f"text-{passage}").write_text(text, encoding="utf-8")
        sentences = voice.phonemize(text)
        counts.append(len(sentences))
        with (output / f"voice-{passage}.ref").open("wb") as pcm:
            for sentence, phonemes in enumerate(sentences, 1):
                ids = np.asarray(voice.phonemes_to_ids(phonemes), dtype="<i8")
                (output / f"voice-{passage}-{sentence}.in").write_bytes(
                    scales.tobytes() + ids.tobytes())
                start = time.perf_counter()
                waveform, = voice.session.run(None, {
                    "input": ids[None, :], "input_lengths": np.asarray([ids.size], dtype="<i8"),
                    "scales": scales,
                })
                print(f"passage={passage} sentence={sentence} ids={ids.size} "
                      f"linux_samples={waveform.size} linux_run_seconds={time.perf_counter()-start:.3f}",
                      flush=True)
                pcm.write(np.rint(np.clip(waveform, -1, 1) * 32767).astype("<i2").tobytes())
    (output / "counts").write_text(" ".join(map(str, counts)))


def compare(output, guest):
    for passage, count in enumerate(map(int, (output / "counts").read_text().split()), 1):
        for sentence in range(1, count + 1):
            binding = f"voice-{passage}-{sentence}.in"
            expected = (output / binding).read_bytes()
            actual = (guest / binding).read_bytes()
            if actual != expected:
                native = np.frombuffer(actual[12:], dtype="<i8").tolist()
                reference = np.frombuffer(expected[12:], dtype="<i8").tolist()
                raise ValueError(f"Native phoneme IDs differ for {binding}: {native} vs {reference}")
        expected = np.fromfile(output / f"voice-{passage}.ref", dtype="<i2").astype(float)
        actual = np.fromfile(guest / f"voice-{passage}.pcm", dtype="<i2").astype(float)
        if actual.size != expected.size or not actual.size:
            raise ValueError(f"PCM length differs for passage {passage}")
        rms = np.sqrt(np.mean(actual ** 2))
        error = np.sqrt(np.mean((actual - expected) ** 2))
        snr = 20 * np.log10(rms / error) if error else float("inf")
        correlation = np.corrcoef(actual, expected)[0, 1]
        print(f"passage={passage} ids=byte-identical sentences={count} pcm=s16le/mono/22050 "
              f"samples={actual.size} snr_db={snr:.2f} correlation={correlation:.7f}", flush=True)
        if not (rms >= 1 and snr >= 30 and correlation >= 0.999):
            raise ValueError(f"Native PCM differs for passage {passage}")


if __name__ == "__main__":
    command, *paths = sys.argv[1:]
    {"package": package, "prepare": prepare, "compare": compare}[command](*map(Path, paths))
