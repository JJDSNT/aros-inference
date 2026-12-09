"""Host reference using installed Flite libraries, without audio devices."""

import argparse
import ctypes as c
import hashlib
from pathlib import Path
import subprocess
import tempfile
import time
import wave

RATE = 16000
FRAME = 320
TEXT = b"The quick brown fox jumps over the lazy dog."
VOICES = ("kal16", "slt")


def synthesize(voice_name, path, text=TEXT):
    flite = c.CDLL("libflite.so.1", mode=c.RTLD_GLOBAL)
    voice_lib = c.CDLL(f"libflite_cmu_us_{voice_name}.so.1")
    flite.flite_init.argtypes = []
    flite.flite_init.restype = c.c_int
    flite.flite_init()
    register = getattr(voice_lib, f"register_cmu_us_{voice_name}")
    register.argtypes = [c.c_char_p]
    register.restype = c.c_void_p
    voice = register(None)
    if not voice:
        raise RuntimeError(f"could not register {voice_name}")
    unregister = getattr(voice_lib, f"unregister_cmu_us_{voice_name}")
    unregister.argtypes = [c.c_void_p]
    unregister.restype = None
    speak = flite.flite_text_to_speech
    speak.argtypes = [c.c_char_p, c.c_void_p, c.c_char_p]
    speak.restype = c.c_float
    try:
        start = time.perf_counter()
        if not speak(text, voice, bytes(path)) > 0:
            raise RuntimeError(f"Flite synthesis failed for {voice_name}")
        return time.perf_counter() - start
    finally:
        unregister(voice)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("voice", choices=VOICES)
    parser.add_argument("replay", type=Path)
    parser.add_argument("--pcm-output", type=Path, help="save padded PCM for native replay")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        wav_path = Path(temp) / "speech.wav"
        elapsed = synthesize(args.voice, wav_path)
        with wave.open(str(wav_path), "rb") as wav:
            if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, RATE):
                raise RuntimeError(f"unsupported PCM format: {wav.getparams()}")
            frames = wav.getnframes()
            pcm = wav.readframes(frames)
        if len(pcm) != frames * 2:
            raise RuntimeError("truncated synthesis")
        silence = bytes(RATE)  # Half a second of mono PCM16.
        padded = silence + pcm + bytes(2 * (-frames % FRAME)) + silence
        replay_file = Path(temp) / "replay.pcm"
        replay_file.write_bytes(padded)
        command = [str(args.replay.resolve()), "energy-v1", str(replay_file)]
        result = subprocess.check_output(command, text=True)
        events = result.splitlines()
        first, last = events[0].split(), events[-2].split()
        if not (
            first[0] == "onset"
            and last[0] == "end"
            and len(silence) // 2 <= int(first[1]) < int(last[1])
            and events[-1] == f"samples {len(padded) // 2}"
        ):
            raise RuntimeError(f"unexpected replay events:\n{result}")
        print(f"voice={args.voice} frames={frames} sha256={hashlib.sha256(pcm).hexdigest()}")
        print(f"synthesis_seconds={elapsed:.6f} rtf={elapsed * RATE / frames:.6f}")
        print(result, end="")
        replay_file.write_bytes(bytes(FRAME * 2))
        if subprocess.check_output(command, text=True) != f"samples {FRAME}\n":
            raise RuntimeError("unexpected event during silence")
        replay_file.write_bytes(bytes(FRAME * 2 + 1))
        if subprocess.run(command, capture_output=True).returncode != 1:
            raise RuntimeError("truncated frame accepted")
        command[1] = "unknown"
        if subprocess.run(command, capture_output=True).returncode != 2:
            raise RuntimeError("unknown adapter accepted")
        print("silence, malformed PCM and unsupported selection passed")
        if args.pcm_output:
            with args.pcm_output.open("xb") as fixture:
                fixture.write(padded)


if __name__ == "__main__":
    main()
