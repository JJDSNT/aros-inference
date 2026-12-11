# VO7 · Native Piper Faber synthesis through inference.library

The native client loads the pinned Piper Faber pt-BR graph as an ORT
Model, opens a Session and submits named tensor requests. The existing
contract accepts INT64 token IDs and token counts plus three FP32
synthesis scales. The graph produces FP32 `[1,1,1,samples]` with a
duration-dependent final extent. The client owns its output buffers and
converts the result to signed 16-bit little-endian mono PCM at 22,050 Hz.
The duration bound in this client is 20 seconds per request.

The optional `tts` build uses ONNX Runtime 1.20.1 Basic minimal on CPU
with the Faber manifest. It includes ConvTranspose, GatherND, CumSum,
NonZero and RandomNormalLike among the operators required in addition
to the JVscribe manifest. The library uses the same ORT adapter and
version 5 named tensor entry point. The operator profiles build
separately so each retains its own reduced set.
[Faber operator and type manifest](../../ports/onnxruntime/piper.config) · [Model pin and notices](../../tests/hosted-fixtures.tsv)

## Qualification

The three reference phrases used four sentence requests at the default
rate. All cases had identical sample counts to the reference. Peak
amplitude ranged from 0.428 to 0.664 of full scale, and the PCM
signal-to-error ratio against Linux ranged from 83.04 to 93.72 dB
across the seven requests.

| Reference phrase | Samples | Audio duration | AROS graph time | Linux graph time |
|---|---:|---:|---:|---:|
| Olá, mundo. | 20,736 | 0.940 s | 0.270 s | 0.262 s |
| A voz do AROS pode ser usada por diferentes aplicações. | 70,656 | 3.204 s | 1.020 s | 0.887 s |
| São três horas e vinte minutos. A temperatura está em vinte e dois graus. | 88,576 | 4.017 s | 1.504 s | 1.034 s |

With the same 31 tokens, rate scales 0.5, 1 and 2 produced 12,032,
20,736 and 37,376 samples. The repeated default-rate request produced
identical PCM in the same session. An undersized destination failed
with the output sentinel and descriptor intact. Model open and session
setup took 22.705 s. The first timed graph execution followed the
short-buffer control. Graph execution took 0.21–1.02 s per request,
with real-time factors between 0.29 and 0.40.

The guest free-memory snapshot dropped by 84.25 MiB on setup and was
unchanged at each request boundary. After session/model release and
library expunge, it was 1.22 MiB below the client baseline. These
snapshots do not measure transient guest memory peaks. The Linux
reference process reached 202.58 MiB peak RSS. The staged library was
17,531,576 bytes. The Make build reused compatible ORT objects and
rebuilt the reduced profile and its library dependencies. The shared
test executor also passed the two JVscribe samples with the previously
qualified STT stage. [Native and Linux measurements](evidence/piper-faber-aros/inference-tts.log)

## Reproduction

```sh
make hosted-x86_64-tts
AROS_TEST_KERNEL=/path/to/kernel make check-hosted-x86_64-tts
```

Use the central hosted x86_64 application SDK and the qualified kernel
from commit `10ec7065694c338c1db32a17a8361e7f74d3f694`, SHA-256
`bfe5a30eb49d0b8f652c765fedd061d0d997a6b9004a00845cc97c07451af42b`.
The test runs in a private 512 MiB hosted guest and retains PCM, wrapped
WAVs and logs under `.inference-build/work/checks/`. The Make test checks
the model and voice config source hashes and regenerates the Basic Fixed
ORT package. The Linux test uses Piper 1.3.0 to produce the pinned
phrase inputs and ORT 1.22.1 to run the reference ONNX graph.
[AROS PR #2659](https://github.com/aros-development-team/AROS/pull/2659) · [Build guide](../../docs/build.md) · [Earlier Faber reference](evidence/voice-models/piper-faber-host.log)

The test uses prephonemized inputs and zero stochastic scales for
repeatability. Native text normalization and phonemization, stochastic
settings, playback, long-text resource qualification and streaming are
separate VO7 work. The conventional and speech.device tracks remain
independent.
