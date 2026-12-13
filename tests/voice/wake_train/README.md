# "Ei, KITTY!" wake model (host training)

A first functional Brazilian Portuguese wake phrase for the hands-free
conversation, approved by the owner on 2026-12-13. Not a commercial-grade
model. "Hey assistant" stays as the infrastructure check.

The recognizer does not change: the model has the same features and
network as the qualified Tiny KWS models, is converted to IFG1 with
`tests/graph/tflite_to_ifg.py` and is described by a `wake.json`
written by `tests/voice/wake_metadata.py`. The phrase is a property of the
model and its descriptor, never of KITTY or the audio process.

## Inputs

Pinned in [sources.tsv](sources.tsv). The trainer is
tiny-keyword-spotting at `a15fe434` (GPL-3.0), already archived as
`.voice-work/inputs/aros-tiny-kws.tar.gz`; it runs on the host as a tool
and is neither linked nor shipped. The scripts here are original and do
not import it: they only write clips in the layout its trainer reads.

## Steps

Work in `.voice-work/wake-train/` (ignored by Git):

1. Extract the archive as `upstream/`, create a Python 3.11 environment
   with tensorflow-cpu 2.18, librosa 0.10.2.post1, soundfile 0.12.1,
   piper-tts 1.3.0, datasets 3.6.0 and scipy (the resolved set is kept in
   `requirements.lock`), then run `python datasets/prepare.py
   speech_commands music noise` in `upstream/`.
2. Download the voices of `sources.tsv` into `voices/` (each with its
   `.onnx.json`) and check the SHA-256 values.
3. `python generate_pt.py voices upstream/datasets ei_kitty --positives 4000
   --near 2000 --generic 3000`: positives from the four pt_BR voices and
   from the 904 en_US-libritts_r speakers reading phonetic spellings
   ([phrases_pt.py](phrases_pt.py)), with pitch and tempo variation;
   Portuguese near misses and everyday speech as negatives.
4. Owner sessions with [record.py](record.py): one or more sessions for
   training (`owner_clips.py train`) and at least one session kept for
   validation only (`owner_clips.py validate`).
5. Train with the upstream trainer for the label `ei_kitty`, convert the
   int8 model to IFG1, write the descriptor (phrase "Ei, KITTY!",
   language pt-BR), validate on the held-out sessions on the host, then by
   16 kHz replay on AROS and live with the headset.

## Generalization

The pinned pt_BR Piper voices are four single male speakers, so the
synthetic positives add the LibriTTS-R speakers (half of them female)
and upward pitch shifts. The owner's recordings help with a real voice
and microphone but are a minority of the positives, so the model does not
depend on one voice. Validation on other people's voices would need their
recordings and consent; until then, generalization is a stated
limitation.

## Data and licenses

- Owner recordings are personal data: they stay in `.voice-work/`, are
  never committed, published or shared, and only local models are
  trained on them.
- Voices: CC0 (faber, cadu, jeff) and CC BY 4.0 (edresson, LibriTTS-R)
  datasets; the voices were fine-tuned from the lessac and ryan base
  voices, whose terms must be reviewed before distributing anything
  derived from them.
- Speech Commands is CC BY 4.0; FMA tracks carry individual Creative
  Commons licenses.
- The trained weights are therefore not distributed until their
  provenance is reviewed (training tool GPL-3.0, synthetic data from the
  voices above, owner recordings).
