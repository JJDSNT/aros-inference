# Native Brazilian Portuguese text to Piper PCM

Faber requires the eSpeak NG IPA inventory, sentence boundaries and the ID
map in its Piper JSON. The runtime adapter uses the source revision named by
Piper 1.3.0, eSpeak NG 212928b394a96e8fd2096616bfd54e17845c48f6, and
utf8proc 2.8.0 for canonical Unicode decomposition. Alternatives such as
Flite and speech.device have useful independent outputs but no demonstrated
Faber parity. A custom pt-BR converter would also need separate pronunciation
and token-parity qualification.
[Piper source pin](https://github.com/OHF-Voice/piper1-gpl/blob/v1.3.0/CMakeLists.txt) ·
[Port, licenses and reproduction](../../ports/espeak-ng/README.md)

The SDK endian header lacked the two little-endian conversions used during
eSpeak static linking. Once linked, the AROS loader rejected the initial
binary. Its relocation table contained 472 R_X86_64_GOTPCREL records, which
the x86_64 loader does not handle. The port disables PIC in both native static
archives and prevents the upstream CMake project from fetching the disabled
libsonic dependency. The host uses CMake to compile the dictionary data from
the locked source. Python on the host prepares the matching Faber model and
phoneme map from model metadata and supplies a test reference. The guest
receives raw UTF-8 and uses no host service for phonemization or synthesis.

The frontend is a separate GPL process. Its numbered bindings carry
deterministic synthesis scales of 0, 1, 0 and INT64 IDs. The MIT consumer
reuses the existing public ORT Model, Session and named tensor requests. A
sentence-count file allows the renderer to use one model session for a
multi-sentence text. These files are private application plumbing.

## Qualification

The SDK was the central hosted x86_64 GCC 10.5.0 installation (source
79f9976d5b1ae5303d9dc292329456253b0acae1, guest and headers
cf305037adbc34dbe47cc1777f2a560eda58232d). The 512 MiB guest reused the
qualified PR #2659 kernel with SHA-256
bfe5a30eb49d0b8f652c765fedd061d0d997a6b9004a00845cc97c07451af42b.
The test reused the already qualified `tts` library stage.

Seven passages produced eleven byte-identical bindings against Piper 1.3.0
on Linux. The corpus includes accents, punctuation, a decimal numeral,
multiple sentences and two replies from the prior native Qwen check.
Malformed UTF-8 returned an error without producing a binding. All seven
joined PCM outputs matched the Linux sample counts, with SNR from 83.04
to 89.90 dB and correlation 1.0000000 at the reported precision.
[Native log](evidence/piper-native-text/qualification.log) ·
[Output hashes](evidence/piper-native-text/pcm.sha256)

The guest reported approximately 84.2 MiB less free memory after loading
the model and session, and confirmed library expunge after rendering the
batch. Model setup took 68.17 s during a concurrent host build, so this
is a bench observation rather than a production latency estimate. The
phonemizer executable was 1,045,304 bytes and the full eSpeak data tree
was 18,449,001 bytes. The full TTS dependency rebuild was interrupted
after the new components and the native chain had been qualified with
the existing TTS stage.

The application accepts UTF-8 files up to 16 KiB and sentences up to 256
IDs. Automatic splitting of longer sentences, held-out pronunciation,
live playback of generated dialogue and other architectures remain
open. Qwen response quality, latency and co-resident memory remain
independent pending work.
