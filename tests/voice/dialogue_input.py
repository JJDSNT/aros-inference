"""Prepare the native model and deterministic Portuguese speech stimuli."""
import json
from pathlib import Path
import sys
import wave

import numpy as np
import onnxruntime as ort
from piper import PiperVoice
from piper.config import PiperConfig

from ort_package import package_model
from piper_faber_host import synthesize

jvscribe, faber, config, output = map(Path, sys.argv[1:])
package_model(jvscribe, output, "jvscribe")
options = ort.SessionOptions()
options.intra_op_num_threads = options.inter_op_num_threads = 1
voice = PiperVoice(config=PiperConfig.from_dict(json.loads(config.read_text())),
                   session=ort.InferenceSession(str(faber), sess_options=options,
                                                providers=["CPUExecutionProvider"]))
for number, text in enumerate(("Meu nome é Helena e moro em Recife.", "Qual é o meu nome e onde eu moro?"), 1):
    pcm, *_ = synthesize(voice, text, np.array([0, 1, 0], dtype=np.float32))
    # Pad before injection to let the selected monitor and capture settle.
    pcm = np.concatenate((np.zeros(4410), pcm))
    with wave.open(str(output / f"input-{number}.wav"), "wb") as audio:
        audio.setparams((1, 2, 22050, 0, "NONE", "not compressed"))
        audio.writeframes(np.rint(np.clip(pcm, -1, 1) * 26000).astype("<i2").tobytes())
    target = np.arange(int(len(pcm) * 16000 / 22050)) * 22050 / 16000
    replay = np.interp(target, np.arange(len(pcm)), np.clip(pcm, -1, 1))
    replay = np.pad(replay, (0, 16000 + (-len(replay) % 320)))
    np.rint(replay * 26000).astype("<i2").tofile(output / f"input-{number}.pcm")
