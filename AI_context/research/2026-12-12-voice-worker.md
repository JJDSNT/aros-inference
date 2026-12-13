# Voice worker and control port

Step 2 of the revised voice sequence: move the dialogue core out of the
Shell client into an application-owned worker with a start, stop and
reset control port and session-generation events. The priorities come
from the owner, in order: a predictable lifecycle, controlled
interruption, consistent sessions and caches, release of every resource,
and restart.

## Design

`C:voice-worker` is a separate program. It owns the language Model,
Session, Context and history, and runs the capture, STT, phonemizer and
synthesis helpers. Clients use `apps/voice-client.c`: the Shell client
`voice-dialogue`, the qualification client, and later the Zune client
that seeds KITTY in aros-kitt. The protocol in `apps/voice-worker.h`
belongs to the application and is not a library ABI.

- **Start.** The client creates a public event port with a unique name.
  It loads `PROGDIR:voice-worker` and starts it as a CLI process with
  `NP_NotifyOnDeath`, sharing the client's output. The worker finds the
  port, loads the model and sends `VOICE_READY` with its private
  control port.
- **Commands.** Text turn, listen turn (live or replayed PCM), reset,
  stop and quit. Each is a client-owned message that the worker returns
  when done.
- **Events.** Ready, stage entered, reply, turn done, stopped, reset done
  and exit. They come from a pool of eight messages owned by the worker,
  which waits for a free event instead of allocating. Every event
  carries the session generation, which stop and reset advance.
- **Stop.** The client puts the stop message in the port and signals
  Ctrl-C to the worker inside one `Forbid()`. The worker runs each
  helper with `RunCommand` in its own process, as the Shell does, so the
  signal reaches capture, generation and playback directly. Helpers may
  consume Ctrl-C, so a stop or quit message waiting in the port also
  counts as a stop. A stop ends the current turn, drops turns queued
  before it, and keeps the stopped turn out of the history. The worker
  clears Ctrl-C only after it has processed the stop message.
- **Exit.** On quit, the worker releases the Context, Session and Model,
  removes and closes the library, and reports whether the handles were
  released and whether the library was expunged. It exits after every
  event has come back. The client waits with `ChildWait` and `ChildFree`
  until the process is gone. If the worker dies without an exit event,
  the client sees `SIGF_CHILD`.

`dialogue-capture` now returns 6 when stopped. Before, it turned the 6
from `ahi_pcm_run` into 20, so the Shell client's stop test could not
match.

A probe confirmed the mechanism before the refactor. A C helper run with
`RunCommand` inside a C process received its arguments, wrote to the
shared output and returned 6 when another task signalled Ctrl-C. It also
ran to completion a second time.
[Probe](evidence/voice-worker/aros-runcommand-probe.log)

## Qualification

`make check-hosted-x86_64-worker-control` uses Qwen2.5 0.5B, the scalar
build and the spoken profile, with live AHI capture and playback. It
stops a turn in each stage:

| Stage | How it is reached | Stop latency |
|---|---|---:|
| Capture | Live AHI capture, stopped after 1 s | 0.10 s |
| Transcription | Replayed utterance | 0.88 s |
| Generation | Text turn | 0.05 s |
| Phonemization | Text turn | 0.37 s |
| Synthesis | Text turn | 5.75 s |
| Playback | Text turn, stopped after 0.5 s | 0.02 s |

Each stop ended the turn as stopped, advanced the generation by one and
left no event of the old generation behind. Capture stopped cleanly
(`ahi_stop=0 interrupted=1 after_stop=0`), playback was aborted, and
generation was cancelled. STT, the phonemizer and synthesis do not check
Ctrl-C, so the stop waits for their bounded step to end. Synthesis is
the slowest at 5.75 s; checking Ctrl-C between sentences in
`piper-pcm` would shorten it.

An idle stop did not leak into the next turn. The text turn after the
six stops produced the same reply as the same turn on a worker started
afresh, so stops left the Session, KV reuse record and history
consistent. Reset advanced the generation.
[Control log](evidence/voice-worker/aros-worker-control.log)

The client held a library reference across three worker lifetimes, so
the library stayed loaded. Free memory changed by −0.28 MB and −0.18 MB
between lifetimes, within the 1 MiB check, and the library expunged when
the client let it go. The residual is not yet attributed.

The guest used the qualified PR #2659 kernel. The PR #2620 driver binary
used in earlier evidence (`4ea95a2d…`, from `a0f75549a8`) is no longer on
disk. The `ahi.device` and `alsa.audio` came from the central
`37ec9a91d0` image, which contains the merged #2620, and were copied
into the reference guest copy.
[Inputs](evidence/voice-worker/aros-worker-control-inputs.txt)

## Library finding: memory not returned after expunge

Without a held reference, every worker lifetime lost about 2.8 MB.
[Unheld run](evidence/voice-worker/aros-worker-control-unheld-library.log)
A client that only opens and expunges `inference.library` shows the
same, so the loss belongs to the library's load and expunge on hosted
AROS, not to the worker.

| Profile | Open and expunge | With model and session |
|---|---:|---:|
| language | 1.38–1.45 MB per cycle | 3.8–4.0 MB per cycle |
| dialogue | 2.83 MB per cycle | 5.2–5.4 MB per cycle |

[Cycle client](evidence/voice-worker/expunge-cycle.c) ·
[Language](evidence/voice-worker/aros-expunge-cycles-language-open.log) ·
[Dialogue](evidence/voice-worker/aros-expunge-cycles-dialogue-load.log)

Earlier checks compared memory after releasing handles, before
`CloseLibrary`, so they did not see this. A hypothesis, not yet tested:
`LoadSeg` on hosted AROS registers each module with `debug.library`,
which copies its `.strtab` and `.shstrtab`. For the language library
those total 1.45 MB, close to the first open-and-expunge loss. The
dialogue numbers do not fit the same arithmetic, and the part added by
loading a model is not explained. The next step is a cycle with a small
test library and with `debug.library` registration traced. If the cause
is in AROS, it goes to upstream as a separate discussion, as agreed for
the libm finding.

## Open observation: crash in a mixed client

One diagnostic client, in the full audio guest, opened and expunged the
library three times itself, with a model and a session, and then started
a worker. The client task faulted, once with an illegal instruction and
once with a bus fault in host code.
[Trap](evidence/voice-worker/aros-mixed-client-crash-trap.txt) ·
[Client](evidence/voice-worker/mixed-client.c)
Minimal clients did not reproduce it: cycles with and without sessions,
creating plain and CLI processes, and reopening the library, all with
and without the PR #2659 kernel. The worker design does not take this
path, since only the worker opens the library and it exits after the
expunge. The observation stays open with its logs.

## Regressions

All six existing dialogue checks pass through the worker with unchanged
criteria and log markers: SmolLM context and reset, the pt-BR text
dialogue, spoken replies on the AHI monitor, Ctrl-C during generation,
live capture of two recorded turns with silence and STT failure
controls, and automatic rearming. The replies and history are those of
the Shell client before the change.
[Results](evidence/voice-worker/regression-results.txt) ·
[Live](evidence/voice-worker/aros-regression-live-dialogue.log) ·
[Stop](evidence/voice-worker/aros-regression-dialogue-stop.log)
