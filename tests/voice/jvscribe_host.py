"""Single-utterance JVscribe CTC smoke test on generated Faber audio."""

import argparse
import importlib.metadata
from pathlib import Path
import time
import wave

import kaldi_native_fbank as knf
import numpy as np
import onnxruntime as ort


def features(path):
    with wave.open(str(path), "rb") as wav:
        if wav.getnchannels() != 1 or wav.getsampwidth() != 2:
            raise ValueError("expected mono PCM16")
        rate = wav.getframerate()
        count = wav.getnframes()
        if not 0 < count <= 20 * rate:
            raise ValueError("utterance exceeds smoke-test duration")
        audio = np.frombuffer(wav.readframes(count), dtype="<i2").astype(np.float32) / 32768
    samples = np.interp(np.arange(len(audio) * 16000 // rate) * rate / 16000,
                        np.arange(len(audio)), audio)
    options = knf.FbankOptions()
    options.frame_opts.dither = 0
    options.frame_opts.snip_edges = False
    options.mel_opts.num_bins = 80
    options.mel_opts.use_slaney_mel_scale = False
    fbank = knf.OnlineFbank(options)
    fbank.accept_waveform(16000, samples.tolist())
    fbank.input_finished()
    return np.array([fbank.get_frame(index) for index in range(fbank.num_frames_ready)],
                    dtype=np.float32)


def read_symbols(path):
    symbols = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        token, index = line.rsplit(maxsplit=1)
        symbols[int(index)] = token
    if (set(symbols) != set(range(503)) or symbols[0] != "<blk>" or
            [symbols[index] for index in range(500, 503)] != ["#0", "#1", "#2"]):
        raise RuntimeError("unexpected CTC vocabulary")
    return symbols


def decode_ctc(log_probs, length, symbols):
    if log_probs.ndim != 2 or log_probs.shape[1] != 500 or not 0 < length <= log_probs.shape[0]:
        raise RuntimeError("unexpected CTC scores")
    emissions = np.argmax(log_probs[:length], axis=-1)
    tokens = [symbols[index] for offset, index in enumerate(emissions)
              if index and (not offset or index != emissions[offset - 1])]
    return "".join(tokens).replace("▁", " ").strip()


def transcribe(model, x, symbols):
    log_probs, lengths = model.run(["log_probs", "log_probs_len"], {
        "x": x[None, ...],
        "x_lens": np.asarray([x.shape[0]], dtype=np.int64),
    })
    length, = lengths
    scores, = log_probs
    return decode_ctc(scores, length, symbols), int(length)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("tokens", type=Path)
    parser.add_argument("wav", type=Path, nargs="+")
    parser.add_argument("--batch-probe", action="store_true")
    args = parser.parse_args()

    options = ort.SessionOptions()
    options.intra_op_num_threads = 1
    options.inter_op_num_threads = 1
    model = ort.InferenceSession(str(args.model), sess_options=options,
                                 providers=["CPUExecutionProvider"])
    symbols = read_symbols(args.tokens)

    print(f"ort={ort.__version__} kaldi_native_fbank={importlib.metadata.version('kaldi-native-fbank')}")
    for path in args.wav:
        x = features(path)
        start = time.perf_counter()
        text, length = transcribe(model, x, symbols)
        elapsed = time.perf_counter() - start
        print(f"file={path.name} feature_frames={x.shape[0]} score_frames={length} "
              f"inference_seconds={elapsed:.6f} transcript={text!r}")
    if args.batch_probe:
        if len(args.wav) < 2:
            parser.error("batch probe requires two utterances")
        one, two = (features(path) for path in args.wav[:2])
        lengths = np.asarray([len(one), len(two)], dtype=np.int64)
        batch = np.zeros((2, max(lengths), 80), dtype=np.float32)
        for i, item in enumerate((one, two)):
            batch[i, :len(item)] = item
        scores, valid = model.run(["log_probs", "log_probs_len"], {"x": batch, "x_lens": lengths})
        decoded = [decode_ctc(item, count, symbols) for item, count in zip(scores, valid, strict=True)]
        print(f"batch_input={batch.shape} lengths={lengths.tolist()} output={scores.shape} "
              f"valid={valid.tolist()} transcripts={decoded!r}")


if __name__ == "__main__":
    main()
