"""Prepare the known half-duplex stimulus and deterministic response."""
import argparse
import json
from pathlib import Path
import re
import wave

import numpy as np
import onnxruntime as ort
from piper import PiperVoice
from piper.config import PiperConfig

from jvscribe_fixture import prepare as prepare_stt
from ort_package import package_model
from piper_faber_host import synthesize

REPLY = "Você disse: olá mundo."
RATE = 22050


def prepare(stt, tts, config, output):
    prepare_stt(stt, tts, config, output)
    package_model(tts, output, "piper")
    options = ort.SessionOptions()
    options.intra_op_num_threads = options.inter_op_num_threads = 1
    voice = PiperVoice(
        config=PiperConfig.from_dict(json.loads(config.read_text(encoding="utf-8"))),
        session=ort.InferenceSession(str(tts), sess_options=options,
                                     providers=["CPUExecutionProvider"]),
    )
    scales = np.asarray([0, 1, 0], dtype="<f4")
    for name, phrase in (("response", REPLY), ("duplex-response", "A resposta está pronta.")):
        sentence, = voice.phonemize(phrase)
        tokens = voice.phonemes_to_ids(sentence)
        (output / f"{name}.in").write_bytes(
            scales.tobytes() + np.asarray(tokens, dtype="<i8").tobytes())
        expected, _, _, _ = synthesize(voice, phrase, scales)
        np.rint(np.clip(expected, -1, 1) * 32767).astype("<i2").tofile(output / f"{name}.ref")
    (output / "silence.pcm").write_bytes(bytes(16000 * 2))


def check(output, guest):
    expected = np.fromfile(output / "response.ref", dtype="<i2").astype(np.float64)
    native = np.fromfile(guest / "response.pcm", dtype="<i2")
    if native.size != expected.size or not native.size:
        raise ValueError(f"Unexpected response duration: {native.size} vs {expected.size}")
    response = native.astype(np.float64)
    error = np.linalg.norm(response - expected)
    snr = 20 * np.log10(np.linalg.norm(expected) / error) if error else float("inf")
    if snr < 30:
        raise ValueError(f"Native response differs from Linux: SNR {snr:.2f} dB")

    # Locate the complete synthesized reply in the live monitor recording.
    monitor = np.fromfile(output / "monitor.pcm", dtype="<i2").astype(np.float64)
    if monitor.size < response.size:
        raise ValueError("Pulse monitor recording too short")
    size = 1 << (monitor.size + response.size - 1).bit_length()
    match = np.fft.irfft(np.fft.rfft(monitor, size) *
                         np.conj(np.fft.rfft(response, size)), size)
    energy = np.cumsum(np.concatenate(([0], monitor ** 2)))
    energy = energy[response.size:] - energy[:-response.size]
    correlation = match[:energy.size] / (np.linalg.norm(response) * np.sqrt(np.maximum(energy, 1)))
    index = int(np.argmax(correlation))
    quality = correlation[index]
    if quality < 0.8:
        raise ValueError(f"Response missing from live monitor: correlation={quality:.4f}")
    print(f"reply={REPLY!r} samples={native.size} rate={RATE} snr_db={snr:.2f} "
          f"monitor_correlation={quality:.5f} monitor_start_seconds={index / RATE:.3f}")
    with wave.open(str(output / "response.native.wav"), "wb") as audio:
        audio.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        audio.writeframes(native.tobytes())


def check_duplex(_output, guest):
    capture = {}
    for condition in ("echo", "barge"):
        mic = np.fromfile(guest / f"{condition}-raw.pcm", dtype="<i2").astype(np.float64)
        clean = np.fromfile(guest / f"{condition}-clean.pcm", dtype="<i2").astype(np.float64)
        if mic.size != clean.size or mic.size < 125 * 320:
            raise ValueError(f"Insufficient paired PCM for {condition}")
        capture[condition] = mic
        echo = slice(90 * 320, 124 * 320)
        raw_power = np.linalg.norm(mic[echo])
        clean_power = np.linalg.norm(clean[echo])
        reduction = 20 * np.log10(raw_power / max(clean_power, 1))
        print(f"condition={condition} samples={mic.size} echo_reduction_db={reduction:.2f}", flush=True)
        if raw_power < 1 or reduction < 6:
            raise ValueError(f"Insufficient measured echo suppression for {condition}")

    report = (guest / "barge.log").read_text()
    onset = re.search(r"barge_block=(\d+) playback_abort=-2", report)
    if not onset:
        raise ValueError("Missing successful abort of the active AHI write")
    start = (int(onset[1]) + 85) * 320
    # The near-end fixture is 0.94 s. Verify physical route quiescence
    # after it ends, while the un-aborted control is still rendering.
    tail = slice(start, start + 16000)
    if tail.stop > min(pcm.size for pcm in capture.values()):
        raise ValueError("Insufficient render tail to check the interrupted route")
    control = np.linalg.norm(capture["echo"][tail])
    interrupted = np.linalg.norm(capture["barge"][tail])
    if control < 1 or interrupted >= control * 0.1:
        raise ValueError("Render tail remains audible on the monitor after abort")
    print(f"monitor_tail_reduction_db={20 * np.log10(control / max(interrupted, 1)):.2f}",
          flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for command, arguments in (("prepare", ("stt", "tts", "config", "output")),
                               ("check", ("output", "guest")),
                               ("check-duplex", ("output", "guest"))):
        child = commands.add_parser(command)
        for arg in arguments:
            child.add_argument(arg, type=Path)
    args = vars(parser.parse_args())
    command = args.pop("command")
    if command == "check-duplex":
        check_duplex(args["output"], args["guest"])
    else:
        (prepare if command == "prepare" else check)(**args)


if __name__ == "__main__":
    main()
