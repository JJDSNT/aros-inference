# Controlled half-duplex dialogue input

The application owns the turn history and audio sequencing. It starts a
new AHI capture for each turn and closes it before calling JVscribe.
WebRTC VAD and the shared PCM endpoint handle frame validation, 100 ms
of pre-roll and discontinuities. A rejected capture or transcript
cannot reach generation or playback. The existing text-to-audio path
remains shared with Shell mode. The phonemizer is an external command
selectable through VOICE_PHONEMIZER.

## Independent input controls

The central hosted GCC 10.5 SDK, corrected kernel and PR #2620 ALSA
overlay ran the capture twice using 16 kHz mono derived from AHI stereo.
The WSLg Pulse monitor received the two pinned Piper-generated Portuguese
stimuli. Both captures detected an endpoint, stopped, and closed.
They delivered 130 and 100 frames, with zero dropped or invalid frames
and zero callbacks after stop. This is a controlled electrical route;
physical microphone and room conditions remain unqualified.

Replay through the native endpoint, acoustic frontend and JVscribe
produced “meu nome é helena e mal em recife” and “homem o nome onde eu
moro”. The reference prompts contain “moro” and “qual é o meu nome”,
respectively. These differences are retained as recognition evidence.
Both native STT calls completed and the standalone library expunged.

The combined ORT build selects the union of the operators from the
existing STT and TTS manifests. The individually reduced profiles are
retained. This build is required for simultaneous ownership of the Qwen
session and sequential STT/TTS model loading in the same library.

The native dialogue negative controls passed in replay. Silence produced
no utterance. A valid speech segment followed by an unavailable STT
model produced a rejected turn. Neither control submitted a generation
request or played a reply. Reset, handle release and library expunge
completed in the same run.
[Capture, replay and rejection logs](evidence/dialogue-live-input)

## Two controlled live turns

The 1 GiB guest accepted both utterances through AHI and rearmed after
playback. The scripted Shell control used two /listen commands to
bound the run and to exercise reset; continuous --listen reuses the same
turn path. It completed capture and playback close, temporary workspace
removal, reset, model and context release, library expunge and guest
shutdown. The second context carried both recognized turns and the
first generated reply. Both control cases suppressed generation and
playback. The monitor check was reapplied to the saved recording with
240 ms separation so that adjacent replies and the next injected input
are distinguishable.

| Measurement | Turn 1 | Turn 2 |
|---|---:|---:|
| Last VAD-positive frame to endpoint, seconds | 0.160 | 0.160 |
| STT including frontend and model load, seconds | 5.320 | 6.480 |
| Qwen generation, seconds | 56.025 | 73.470 |
| Phonemization, seconds | 0.855 | 0.520 |
| Synthesis including model load, seconds | 10.710 | 7.595 |
| AHI write, seconds | 3.035 | 4.245 |
| Last input audio to first reply audio on Pulse monitor, seconds | 73.460 | 88.640 |
| Free guest bytes after STT model load with Qwen resident | 334461024 | 331721584 |
| Free guest bytes after Piper model load with Qwen resident | 356126096 | 355642368 |

Monitor intervals use 20 ms RMS blocks and describe the electrical route.
Memory values are guest free snapshots. The system reported 1059672432
free bytes at exit. The first transcript confused “moro” with “mal” and
the second started with “homem”. The second response recalled Recife
but claimed that the name had not been given even though the prompt
contained Helena. This run qualifies the integration and exposes
separate recognition and semantic recall failures.

The integrated run used the pinned source and SDK with a resumed
incremental runtime build, plus linked output from the existing WebRTC
archive. The public Make targets were checked for prerequisite expansion.
A clean build and acoustic qualification with a physical microphone
remain open. The observed STT errors and unreliable recall are concrete
limits for unscripted interaction. The launch path remains half-duplex
with no wake word or speech interruption.
[Native trace](evidence/dialogue-live-input/integrated-native.log) ·
[Monitor measurements](evidence/dialogue-live-input/integrated-monitor.log)

## Automatic session

The bounded Shell option `--listen 2` rearmed capture after playback
with no intervening Shell command and exited after two successful
replies. The recorded input-to-reply intervals were 56.92 and 83.30 s.
The second reply recalled Helena and Recife in the run with an explicit
transcript/assistant instruction. The same stimuli still exposed STT
errors, and Qwen added unsolicited follow-up questions in both replies.
The monitor recorder hears the injected user as well as the guest.
The checker now exports the observed reply intervals separately.
[Automatic native trace](evidence/dialogue-live-input/automatic-native.log) ·
[Monitor measurements](evidence/dialogue-live-input/automatic-monitor.log)

## Session stop toward Workbench

The Shell application latches Ctrl-C across a turn. Generation cancels
its request and drains the completion before releasing it. Playback
aborts outstanding AHI I/O and waits for completion before closing the
device. If a synchronous helper returns with a stop pending, the
application discards the result and skips the next stage.

The native generation control signaled after request submission and
verified cancellation, zero reply, zero playback and library expunge.
A separate playback control reported an aborted AHI write, device
close, workspace removal and library expunge. In the capture control,
a signal sent to the parent did not end the synchronous helper early.
The capture closed at its existing 12-second boundary and the session
exited. Immediate stop propagation to the capture child and interruption
of synchronous STT and synthesis remain open, along with session reset
through a Workbench-facing control channel.
[Generation](evidence/dialogue-live-input/stop-generation.log) ·
[Capture](evidence/dialogue-live-input/stop-capture.log) ·
[Playback](evidence/dialogue-live-input/stop-playback.log)
