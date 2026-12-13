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
