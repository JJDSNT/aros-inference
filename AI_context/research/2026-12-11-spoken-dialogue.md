# Shell text to spoken Qwen dialogue on AROS

The opt-in `--speak` mode uses the same ChatML history as the textual
demonstrator. The optional combined profile links the existing llama.cpp
and Piper ORT adapters into one inference.library. After generation
completes, the application writes the actual reply to a private RAM
directory and runs the native eSpeak and Piper tools sequentially. Qwen
remains loaded while the Piper helper owns a short-lived model and
session. The application writes the resulting 22,050 Hz mono PCM through
AHI unit 0, waits for completion and cleans up the RAM files before
accepting the next turn. The inference ABI is unchanged.
[Make targets and setup](../../docs/build.md)

## First native run

Hosted x86_64, 1 GiB guest, central GCC 10.5.0 SDK, the PR #2659
qualified kernel and PR #2620 ALSA overlay. The combined library was
linked using the previously qualified Piper ORT and llama.cpp archives.
The full unified Piper rebuild was still running during this control.

Qwen produced “Olá Helena! É um prazer cumprimentar você.” in 143.26 s.
The phonemizer produced two sentence bindings. The Piper loaded snapshot
showed 357,545,520 free guest bytes with both models resident. Synthesis
and staging brought elapsed time to AHI submission to 171.44 s from
turn processing start. This is a submit timestamp and excludes monitor
transport latency. AHI completed a 108,544-byte write, equivalent to
2.46 s of PCM, and the independent monitor contained the reply.
The first run exhausted its 450 s boot timeout before reporting a
second reply. The host was also compiling the full Piper dependency
profile, so these latencies do not establish a dedicated-machine budget.

The second run produced and played two actual responses. AHI submitted
2.461 s and 2.891 s of audio, with 2.260 s and 2.820 s active spans in
the Pulse monitor. The second turn used one prior exchange in its prompt,
but Qwen responded “Olá, Recife!” and failed the semantic recall gate.
The two-turn run exhausted its 600 s wall limit before reporting reset
and expunge. A separate one-turn control completed AHI close, temporary
directory removal, handle release, library expunge and guest shutdown.
[Two-turn log](evidence/spoken-dialogue/two-turn-timeout.log) ·
[Monitor](evidence/spoken-dialogue/two-turn-monitor.log) ·
[One-turn teardown](evidence/spoken-dialogue/one-turn-close.log)

## Final two-turn control

The helpers use NIL: for standard input. The final hosted run passed both
AHI writes, independent monitor checks, workspace removal, reset, model
and context release, library expunge and guest shutdown. The second reply
correctly recalled Helena and Recife. The earlier semantic miss remains
evidence of limited Qwen reliability. Time from each turn to AHI submission
was 186.43 s and 252.87 s while the host was also compiling ORT. The lowest
reported free memory after synthesis with both models resident was
357,089,184 bytes (340.55 MiB), a snapshot rather than a peak measurement.
The monitor check establishes playback, with no end-to-end measurement of
first audible latency. Live input, interruption by speech and interactive
latency remain open.
[Native run](evidence/spoken-dialogue/final-native.log) ·
[Monitor and recall](evidence/spoken-dialogue/final-monitor.log)

The unrestricted `make hosted-x86_64-piper-text` rebuild completed.
`make hosted-x86_64-spoken-dialogue` linked the combined profile against
the rebuilt Piper archives. With that stage and without the concurrent
ORT build, `make check-hosted-x86_64-spoken-dialogue` passed playback,
semantic recall and teardown again. AHI submission took 49.50 s and
67.40 s from the start of each turn. The monitor registered active
audio spans of 2.24 and 2.02 s.
[Unified build run](evidence/spoken-dialogue/unified-native.log) ·
[Monitor and recall](evidence/spoken-dialogue/unified-monitor.log)
