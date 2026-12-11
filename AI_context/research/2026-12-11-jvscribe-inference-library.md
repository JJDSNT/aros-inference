# VO6 · Native JVscribe through inference.library

The native replay client opened the staged AROS library from disk and
explicitly selected the ORT CPU backend. Kaldi-native-fbank supplied
features from each locked Brazilian Portuguese PCM sample. The client
loaded the ORT graph as a Model, ran it through a Session and decoded CTC
locally using the pinned vocabulary. Both transcripts and every CTC frame
decision matched Linux. [Run evidence](evidence/jvscribe-ort-aros/inference-stt.log)

| Sample | Feature frames | Valid CTC frames | Guest graph wall time | Linux graph wall time with native features | Transcript |
|---|---:|---:|---:|---:|---|
| A | 94 | 22 | 0.140 s | 0.095 s | olá mundo |
| B | 320 | 78 | 0.410 s | 0.260 s | a voz do arus pode ser usada por diferentes aplicações |

The load took 18.85–19.78 s in the 512 MiB guest. Available guest memory
fell by 104.9 MiB after load and was 1.53 MiB below the initial snapshot
after session release and library expunge. These are free-memory
snapshots across setup and teardown. The Linux process peak RSS was
185.4–213.2 MiB for the native-feature comparison. The staged library was
17,243,280 bytes. Maximum feature differences against Linux were
0.000042 and 0.000293. With identical native features, maximum score
differences were 0.00000763 and 0.826. CTC frame argmax matched throughout.

The opt-in library profile appends the experimental synchronous
`InfRunTensorRequestA` vector. Existing vector offsets and entry points
are preserved. The named tensor contract takes contiguous FP32 and INT64
inputs with actual dimensions and caller-owned output buffers with explicit
capacities. Output sizes and dimensions are committed only after every
output has been checked. The replay rejected an undersized second output
and verified that the first output and descriptors remained intact.
The file-backed Model owns one ORT graph instance shared by its logical
sessions through the existing backend lock. The client releases the Model
handle before running, then closes the Session and checks library expunge.
Feature extraction, CTC and vocabulary stay in the client.

```sh
make hosted-x86_64-stt
AROS_TEST_KERNEL=/path/to/kernel make check-hosted-x86_64-stt
make check-hosted-x86_64-core check-hosted-x86_64-language
```

The native test uses the qualified central hosted x86_64 SDK and the
kernel built from `10ec7065694c338c1db32a17a8361e7f74d3f694`, SHA-256
`bfe5a30eb49d0b8f652c765fedd061d0d997a6b9004a00845cc97c07451af42b`.
Automatic MLAS dispatch remained enabled. The earlier standalone replay
confirmed identical scores across three corrected-kernel boots. The
independent INT64 Add control passed with file and memory loading at
extents 1 and 5. Core and language smoke regressions passed. The build
reused pinned compatible port artifacts. [AROS PR #2659](https://github.com/aros-development-team/AROS/pull/2659) · [Standalone replay](evidence/jvscribe-ort-aros/pr2659-replay.log) · [INT64 control](evidence/jvscribe-ort-aros/int64-pr2659.log)

Qualification is limited to the two locked PCM samples in hosted
x86_64. Live recognition, streaming, long files, broader corpus quality
and STT contention remain open.
