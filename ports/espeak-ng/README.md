# Native Piper text frontend

Build with `make hosted-x86_64-piper-text` and qualify with
`make check-hosted-x86_64-piper-text`. The check uses the existing hosted x86_64
SDK and `AROS_TEST_KERNEL` overlay described in the build guide. The build
does not acquire models. The check pins the Faber model, JSON, and Linux
reference through the existing fixture and wheel locks.

The Faber JSON selects eSpeak NG and the `pt-br` voice. Piper 1.3.0 pins the
eSpeak revision in this port. A different frontend would have to reproduce
its pronunciation, IPA segmentation and model-specific token mapping.
Flite, AROS speech.device and a Portuguese grapheme-to-phoneme implementation
remain possible independent synthesis paths. Their phoneme output has no
demonstrated equivalence with Faber. The eSpeak CLI alone was also considered,
but its generic IPA output does not carry the clause boundaries required to
preserve the Piper mapping and sentence pacing.

The source lock records both archives and checksums. Make builds an eSpeak
host tool to compile the portable voice tables, then builds the target C
archives without async playback, libsonic, libpcaudio, MBROLA, Klatt or
speech-player. The tracked patch supplies the AROS endian macros, disables PIC in both guest archives and prevents
the pinned CMake project from fetching libsonic when it is disabled. The
native frontend uses utf8proc for UTF-8 validation and NFD. It removes
language-switch annotations, as Piper does, explicitly preserves clause
punctuation, and packs supported symbols using the map supplied by the user.
The architecture and output binding layout were qualified on little-endian
hosted x86_64.

The GPL-3.0-or-later frontend is a separate Shell application, linked only to
eSpeak NG and utf8proc. The generated stage ships their license notices under
`Voice/licenses`. Preserve those notices and supply corresponding sources
when distributing the GPL executable or its covered voice data. The
independent `piper-pcm` application consumes ordinary model tensors through
the existing inference.library ABI. Faber licensing is recorded with the
[model qualification](../../AI_context/research/2026-12-11-piper-faber-inference-library.md).

## Run on AROS

Deploy `C/piper-phonemize` and `Voice/` from the
`hosted-x86_64/piper-phonemizer` stage, `C/piper-pcm` from
`hosted-x86_64/piper-text` and the library from `hosted-x86_64/tts`.
Use matching Faber ORT and map artifacts from the check directory, or
generate the map from the matching Piper JSON with
`python3 ports/espeak-ng/piper_map.py MODEL.onnx.json faber.map`. That command
converts metadata and is only needed when packaging a model. Runtime
phonemization and synthesis take place entirely inside the guest.

```text
C:piper-phonemize SYS:Voice SYS:faber.map RAM:reply.txt RAM:reply
C:piper-pcm SYS:faber.ort --join RAM:reply RAM:reply.pcm
```

Use a separate output stem per concurrent job. The frontend takes UTF-8
text up to 16 KiB and commits the job by writing the sentence-count file.
Each numbered binding is limited to 256 IDs. The renderer reads the count,
uses one model session and appends the sentences in order to a single
22,050 Hz mono signed 16-bit PCM file. It can hold up to 20 seconds of
waveform per sentence. There is no streaming, automatic splitting of an
overlong sentence, or playback in this step.
