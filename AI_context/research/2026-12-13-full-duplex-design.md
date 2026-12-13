# Full-duplex conversation: design for the closing increment

2026-12-13. Owner decision: the current increment closes with a functional, natural full-duplex conversation in KITTY. It includes wake word, multi-turn conversation, fluid playback, barge-in by voice, recognition of the interruption and continuation of the conversation. Self-interruptions must be absent in the qualified scenarios. Half-duplex is the intermediate stability milestone and a qualified alternative mode. This is not definitive full-duplex maturity. If real acoustic tests show disproportionate difficulty, the closure point is re-evaluated with the owner before scope is reduced. Afterwards, effort moves to ModelHub. Related: VO8 (echo cancellation), VO9 (half-duplex), VO10 (barge-in), W2–W4 (wake word), TB4 (streaming playback).

## Persistent audio component

One reusable component owns the audio devices for both modes. It is not coupled to KITTY, to the current models or to one echo canceller.

- **Audio process.** A persistent helper process (`voice-audio`), started once per session by its owner (today the voice worker; later possibly a shared service, W4) and controlled through Exec messages, like the worker's own protocol. A process rather than a task inside the worker for three reasons: it keeps the C++ WebRTC (VAD, AEC3) and SpeexDSP dependencies out of the worker; it cannot be delayed by the worker's blocking calls; and other clients can reuse it. It grows out of `dialogue-capture`, which already links the WebRTC VAD. It runs at priority 5: above the compute tasks (0, including the inference.library worker and the voice worker), below input and system tasks. It never calls inference.library and never blocks on synthesis or generation. All of its work is bounded per 20 ms block.
- **Capture.** AHI recording at 16 kHz mono, continuous while the component is open, using the qualified sampler (`tests/voice/ahi_pcm_input.c`, promoted to the component). Sample positions and generation numbers mark gaps.
- **Playback.** The TB4 chunk queue (`apps/voice-playback.c`) moves under the component's ownership. Every chunk handed to AHI is also written, resampled to 16 kHz, into a **render reference ring** indexed by the sample position at which it was submitted. An underrun or restart starts a new reference timeline.
- **Echo canceller interface.** A small engine table: open (rate, frame, tail), process (capture block, aligned reference block → cleaned block), reset, close, plus a report of algorithmic delay. SpeexDSP floating point is the first engine because it has live VO10 evidence. AEC3 and fixed-point SpeexDSP remain candidates behind the same table, and qualifying them is not required for closure. With the canceller off (half-duplex, or no engine), cleaned = raw.
- **Alignment.** At each playback timeline start, the render-to-capture delay is estimated by correlation, as in the VO10 probe, and the reference is read at that offset. The engine's own adaptive filter covers the residual.
- **Consumers.** Cleaned 16 kHz blocks go to a bounded ring. Consumers read it in their own tasks:
  - the endpointer (WebRTC VAD) for turns;
  - the barge-in detector;
  - the wake-word detector.

  A slow consumer loses blocks and sees a gap; it never delays the audio task. The wake-word consumer runs in the owner (the worker), which reads cleaned blocks from the audio process while it is idle; it runs its model through inference.library there, never in the audio process, upsampling to 44.1 kHz for the current KWS frontend. That frontend uses only 20–8000 Hz, which 16 kHz preserves; to be checked with replayed fixtures.
- **Events.** Onset, end of speech, wake, barge-in, gap, underrun and playback position go to the owner through a message port, each with sample positions and the timeline.

## Modes

| | Half-duplex | Full-duplex |
|---|---|---|
| Capture during playback | Ignored by consumers | Cleaned by the echo canceller and watched for barge-in |
| Wake word | While idle | While idle |
| Follow-up turn without wake word | After each reply, for a bounded time | Same |
| Interrupting the reply | Stop button | Voice (barge-in) or Stop button |
| Echo canceller | Off | On (first qualified engine) |

The mode is a runtime setting of the same component. Full duplex falls back to half-duplex when no engine is available or the owner turns barge-in off.

## Barge-in

The detector confirms speech in the cleaned signal: VAD over several consecutive frames plus the residual/raw energy condition from VO10, with a minimum duration. On confirmation:

1. The playback queue is aborted at once (AHI abort, in the audio task).
2. The owner cancels generation (the request is cancelled at the next slice) and drops pending synthesis. A Piper call in progress finishes, at most about 1 s of compute, without audio.
3. Capture continues from a pre-roll before the onset, so the start of the interruption is kept. The endpointer closes the turn as usual.
4. History is updated (below) and the interrupting utterance becomes the next turn.

Measured costs that apply: synthesis contends with generation for the library lock (TB4 matrix), but the audio path does not use the lock. Barge-in detection and the silence that follows it are independent of inference. Only the next reply's start waits for the lock.

## Generated, synthesized and played text in history

The voice infrastructure tracks three quantities for every reply, plus what is kept:

- **Generated:** the text the model produced (possibly cancelled).
- **Synthesized:** the segments rendered to audio, with their sample counts.
- **Played:** the audio actually heard, as a sample position.
- **Kept in history:** the policy below.

The played position comes from the AHI result (`io_Actual` of the aborted write plus completed chunks). The render-to-capture delay estimate is subtracted, because audio still in the device buffer was not heard. The position is taken at the detected **onset** of the interruption, not when it was confirmed, because the person stopped listening when they began to speak.

Proposed policy:

- **Uninterrupted reply:** keep the reply as generated (today's behaviour).
- **Interrupted reply:**
  - keep the segments fully played;
  - from the segment in progress, keep its text up to the proportional position (played samples / segment samples × characters), moved back to the previous word boundary;
  - end it with "…".
  - Text generated or synthesized but not heard is **not** kept: the person never received it, and the model must not refer to it as said.
  - No marker such as "[interrupted]" is added, because the model could imitate it in later replies.
- **Interrupted before any audio** (during transcription or thinking): no assistant turn is kept. The interrupted user turn and the new utterance join as one user turn, which is what the person meant.

The proportional position is accurate to about a word or two, because Piper speaks at a roughly uniform rate. Exact alignment from the synthesizer's phoneme durations is a later refinement, once a backend exposes them. The client receives the played text with the turn result, so KITTY can show what was heard.

## Architectural references for future evolution (owner, 2026-12-13)

Recorded at the owner's request when step C was approved. These are
references for later evolution, not new requirements or acceptance
criteria of this increment.

- **Barge-in in the audio process.** Detecting the interruption and
  stopping playback inside voice-audio keeps the interruption independent
  of the worker's availability and of the inference backends: a busy
  generation, synthesis or model load must not delay the person's
  ability to interrupt.
- **Echo cancellation as an interface.** The echo engine is selected per
  audio route and allows different implementations: pass-through (a
  headset or a route without an acoustic echo path), SpeexDSP and WebRTC
  AEC3, with their render reference and delay estimate behind the same
  interface. The detector and the owner do not depend on which one runs.
- **The start of the user's speech.** Keeping the beginning of what the
  person says when they barge in (the pre-roll and the speech run that
  triggered the barge-in) is an important property of the conversational
  experience, not an implementation detail.
- **Played text is an approximation.** Estimating the text of a partly
  played segment in proportion to the audio played is acceptable for this
  proof of concept, but it is an approximation. More precise
  correspondence between synthesized text, played audio and what was
  actually heard (for example timing from the synthesizer, word or
  phoneme alignment, output latency) can be evaluated later.
- **History belongs to the future agent layer.** How this test bench
  manages history (played text, merged interruptions, trimming) must not
  anticipate or limit the responsibilities of the future agentic layer,
  which will own memory and context policy.
- **Modes stay configurable.** Half duplex and full duplex remain
  configurable operating modes, and neither depends on a specific wake
  word model.

- Test-bench optimization (owner, 2026-12-13): the voice test bench keeps
  only the first line of a reply, but generation continues to the token
  cap after the line break (observed: about 20 s of discarded generation
  after "…Minas Gerais:"). Stopping generation at that break is an
  optimization specific to this bench, not a general restriction: the
  conversational pipeline must support multi-paragraph replies.

## Evaluation criteria (owner refinement)

The main criterion is functional behaviour:
- no self-interruptions;
- the person's intervention is recognized;
- the conversation continues naturally.

Echo reduction in dB is a technical indicator only. A negative first result in step A does not decide closure in half-duplex. First diagnose its cause:
- the Windows/RDP/WSLg environment (latency, jitter, the system's own processing of the microphone);
- the timing of the playback reference (delay estimate, timeline restarts, drift);
- the canceller's configuration (tail length, frame, residual detector);
- an effective limitation of the approach.

Only difficulties shown to be disproportionate lead to a joint re-evaluation of the closure point. Not every acoustic condition or engine needs to be covered. Half-duplex stays a qualified operating mode in its own right, not only a transitional stage.

## Acoustic step A: results (2026-12-13)

Owner's Dell Inspiron, built-in speakers and microphone, through Windows → RDP → WSLg. [Evidence](evidence/acoustic-path-2026-12-13/)

- **VO10 probe on the speakers:** all six runs (three echo-only, three barge-in) stopped at calibration. The probe searches the echo within 0–700 ms and needs a correlation of at least 0.5; it found 0.18–0.26. No echo-only or barge-in result. The transcription step then crashed in AROS on the missing interruption file, a robustness bug of the test client to fix.
- **Host path with the repeated phrase** (`tests/voice/acoustic_path.py`): the echo is strong, 15–26 dB over silence. Measured from the first onset, the speaker-to-microphone delay was 0.85–1.4 s, varying about 0.5 s between playbacks: buffering in the RDP audio path, beyond the probe's window.
- **Sweep on the speakers:** echo 27–30 dB over silence, but only **9.4–10 dB** of it is linearly cancellable (synthetic controls: 29 dB for a linear echo, 14 dB for a distorted one). A linear canceller such as SpeexDSP would leave the residual 17–20 dB over silence, enough for voice-detected barge-in to interrupt itself. Likely causes are distortion in the small speakers and processing of the microphone by Windows or the Dell audio software; whether audio enhancements were enabled is unknown.
- **Sweep on a Bluetooth headset** (Windows output and input): no coherent echo (0.1–0.3 dB linearly cancellable, no clear impulse).

Diagnosis, following the evaluation criteria: the failure is in the environment (a long, variable delay and a largely nonlinear echo on this notebook's speakers), not in the timing of the reference or in an effective limitation of the approach. Consequences:
- the delay estimate searches up to about 2 s and runs per playback timeline (already in the design);
- full duplex is validated first on the owner's headset, isolating the logic (barge-in, interruption, continuity) from the speaker echo;
- the notebook speakers remain a separate case for later. Retry with Windows audio enhancements off, and an interruption strategy robust to residual echo: barge-in by wake word during the reply, or a residual detector tuned to this path.

## Plan

1. **Acoustic test A** with the owner (`tests/voice/acoustic_duplex.py`): the VO10 probe on the real speakers and microphone. It measures echo delay and reduction, the echo-only control and recognition of the interruption, and decides go / re-evaluate.
2. Audio component with capture, playback queue and reference ring, plus half-duplex hands-free (wake word, follow-up turn) on it. Then the intermediate stability milestone.
3. Echo canceller interface with the SpeexDSP engine, alignment, barge-in detector and the history policy. KITTY controls for mode and barge-in.
4. Replay checks: echo-only control, barge-in with speech, wake word positive and negative, Stop, follow-up, release on exit. Then sessions with the owner over several turns.

## Steps B and C: host results (2026-12-13)

Hosted x86_64, executed (not source findings). Evidence:
[evidence/full-duplex](evidence/full-duplex/).

- **Audio process.** `C:voice-audio` owns capture (AHI record hook,
  16 kHz), the playback queue, WebRTC VAD endpointing and the barge-in
  detector, at priority 5, without calling inference.library. Half
  duplex is the default; `VoiceDuplex=full` selects full duplex. The
  echo-cancellation interface has a single built-in engine, pass-through
  (`none`); SpeexDSP and AEC3 plug into it later for speaker routes.
- **Hands-free (step B).** `handsfree` passes: the replayed "Hey
  assistant" wakes (score 0.996), another phrase does not (peak about
  1e-6), the first turn is answered and spoken, and the mode leaves
  cleanly. The wake model is a file with a flat `aros-wake-1`
  descriptor; nothing else names the phrase.
- **Full duplex (step C).** `full-duplex-route` passes on a route without
  an acoustic echo path, like a headset. The guest captures from a virtual
  microphone (a PulseAudio null sink kept live with silence). Speech
  injected 0.5 s into the first reply barges in after 10 blocks (200 ms).
  The audio process stops playback by itself, generation is cancelled,
  and history keeps the heard part, "Aqui está uma…", by proportional
  estimate. The interrupting speech, with its start kept (pre-roll),
  becomes the next turn: "homem nome onde eu moro", which is the same STT
  quality as the live-dialogue fixture. The reply used the context. The
  following reply, with nobody speaking, played to the end with no
  self-interruption.
- **Regression.** Through make on the official build:
  full-duplex-route, live-dialogue, handsfree, spoken-dialogue,
  dialogue-stop, worker-control and KITTY (Qwen2.5 1.5B pt-BR, AVX2) all
  pass. live-dialogue now accepts the spellings "helena" and "heleena":
  on the same capture length JVscribe gives either, depending on the
  real-time block alignment.

Diagnosis notes:
- WSLg's RDP audio channel stalled for seconds while the owner's Windows
  output was healthy, and Windows later moved the output from the
  headset to the monitor speakers. The automated checks therefore run on
  a temporary null sink (`AROS_TEST_PULSE_SINK`); the RDP route is kept
  for the owner's sessions, with a test tone first.
- The ALSA AHI driver's full duplex is not the limit. A guest probe
  (record hook at 16 kHz with `ahi.device` playing) kept 50 capture
  blocks per second before, during and after playback, and with a
  priority-0 CPU-bound task running.
- The failure was in the worker: the first reply was armed only once
  the audio process existed, and the armed listen's silence wait expired
  during generation. Now a listen armed through a reply waits from
  `REPLY_DONE` (sent after every reply, even one without audio), ABORT
  or a barge-in.
- The voice-dialogue stage build recompiles the whole WebRTC library when
  `voice-audio.c` changes (ISSUE-0026). Diagnostic iterations used a
  targeted relink into a separate stage; the evidence above comes from
  the official build.

## Owner session on the headset (step D, first attempt, 2026-12-13)

Interactive session with `tests/voice/kitty_session.py` (KITTY on the
WSLg desktop, real Windows route, full duplex, echo guard off, Qwen2.5
1.5B pt-BR AVX2). The session log stays local: it holds transcripts of
the owner's speech.

Owner verdict: functional but poor; both the algorithm and the
responsiveness need substantial work. The increment is not qualified by
this session.

Worked:
- Capture and recognition of the owner's speech, after the fixes below;
  context across turns.
- Barge-in while KITTY speaks, twice: stopped about 0.8–1.0 s into the
  reply; history kept the heard part ("Não, sou…", "Sim, eu posso…").
- No self-interruption on the headset: KITTY's own voice reaches the
  microphone at RMS 300–640, below the barge-in level.

Poor:
- Responsiveness: 15–25 s from the end of the owner's speech to the first
  audio, almost all of it the language model's first token (the 1.5B model
  reprocesses the history every turn). Reusing the processed conversation
  state between turns is the main candidate.
- Speech said over KITTY arrived short and quiet (RMS peaks 1700–2700
  against 20,000+ for the owner's normal speech) and the STT rejected it
  twice. Not yet diagnosed.
- "Hey assistant" was hard to say for a Portuguese speaker; the detector
  reached 0.98 in one window but requires two. The pt-BR "Ei, KITTY!"
  model replaces it.
- The model's replies: one short line, self-identification as another
  assistant, an unprompted refusal in English.

Fixed during the session in voice-audio (configurable; executed on the
owner's route; the official build and full regression are still pending):
- Capture ring raised from 16 blocks (0.32 s) to 256 (5.12 s): the RDP
  route delivers the microphone in bursts, and the ring dropped 2.7 s of
  one utterance.
- `VoiceMinSpeech` (default 0.2 s): shorter sounds are noise and the
  listen goes on; the onset, and therefore an interruption, counts only
  then. `VoiceEndSilence` (default 0.6 s) replaces the 160 ms end that
  cut real speech at the first pause.
- `VoiceSpeechLevel` (RMS, default 400, 0 disables): faint sounds the VAD
  accepted (breath, rustle, RMS about 200) no longer start utterances.
- Worker: a new Talk listen is no longer a THROUGH listen (in full duplex
  it was treated as a pending reply and ignored speech).
- `VoiceInterruptEarly` (default off): speech while a reply is still
  generated, before any audio, no longer interrupts it. With an open
  microphone and a long generation, stray sounds cancelled every reply
  before it started. This departs from the approved design (merging an
  interruption before audio with the previous turn), which stays
  available with the setting on; it is the owner's decision.
