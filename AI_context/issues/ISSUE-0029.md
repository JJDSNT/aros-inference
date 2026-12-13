# ISSUE-0029 — A second process fails through a resident inference.library

Status: open defect, **priority: next work item** (owner decision, 2026-12-13: fix the root cause before the Passarela E3 qualification; no workaround in clients, no artificial restriction on the library lifecycle; scope bounded to this defect). Found the
same day by the Passarela Express E2 checks (aros-passarela ISSUE-0001).
Present on `main` before ISSUE-0028. The owner decided not to start the fix
now: Passarela's functions are qualified in isolation, and the integrated
limitation is documented in aros-passarela ISSUE-0001. Running clients
with an expunge in between is a test isolation measure, not a fix.

## Reproduction (hosted x86_64, pair 2026-12-12-37ec9a91d0-image)

Two Shell commands in one boot, the library not expunged in between:

1. Process A opens inference.library, reads a model file through it (a
   GGUF load and release, or a model query of a GGUF), closes the
   library and ends. The library stays resident.
2. Process B opens the library and reads a model file through it.

Results:

| Library | A | B | Outcome |
|---|---|---|---|
| `main` language profile (6.0) | load + release | load | B hangs (killed at 300 s) |
| `e2-model-query` dialogue (7.0) | query or load | load and generate | B traps in `posixc.library` `__strtoll_StdCBase_relwrapper` |
| `e2-model-query` dialogue (7.0) | query of a GGUF (Passarela ASSESS) | query of an ORT file | B hangs |
| any | open and close only | load and generate | passes |
| any | A expunges the library at exit | load and generate | passes |

The existing checks end their clients with `RemLibrary`, so they never
run this sequence. The voice worker keeps one long-lived opener.

## Trigger narrowed (2026-12-13, Passarela E3 evaluation)

With [`passarela-probe.c`](../research/evidence/issue-0029/passarela-probe.c),
which assesses three packages (a SmolLM GGUF, a Piper ORT file with its
JSON config, a `gpt2` GGUF) through passarela.library and the model query.
Each log, `probe-x1.log` to `probe-x9.log`, is from one fresh boot:

| Boot | Sequence | Outcome |
|---|---|---|
| x1 | one process, three rounds over the three packages | passes |
| x2, x3 | two processes concurrently (`Run`), then a third after both ended | passes |
| x4, x5 | first user in a `Run` task or in the Shell, then more in the Shell or a `Run` task | passes |
| x6, x8 | probe, probe, probe, `Passarela ASSESS piper`, probe, all in the Shell | passes |
| x7 | `Passarela ASSESS smollm`, then `Passarela ASSESS piper` | second hangs |
| x9 | `Passarela ASSESS smollm`, then probe | probe hangs |

So the failure follows the first process that used the library: when it
read only GGUF files (llama.cpp path: `ASSESS smollm`, `first.c`, a load
in `first4.c`), every later process failed; when it read a GGUF and then
an ORT file, no later failure was seen. Repeated use inside one process
always passed. Process boundaries alone, concurrency and `Run` versus
Shell do not decide it. Whether the result is deterministic is not known.

## Hypothesis (not yet confirmed)

The library links the C runtime statically through libautoinit
(`posixc_autoinit`, `__posixc_stdstreams`, relbase wrappers). The C
runtime state that the first file access initializes appears bound to
the first process that used it, and is invalid for the next process
once that one has ended. Candidates: per-opener C library bases stored
once in the library, stdio streams, locale. Opening and closing alone
does not trigger it.

## Pass criteria

- The sequences above pass for the llama.cpp and ORT backends, scalar
  and AVX2, without the expunge.
- A regression check runs two clients in sequence with the library
  resident.
- Existing checks pass unchanged.

## Trap observed

`e2-model-query` dialogue library, process B `pasinfer` (load and
generate after a resident query by `Passarela ASSESS`):

    [KRN] Trap signal 11
    RIP=0000000042710909 RAX=00000000427108e0 RDI=0000000042673ffa
    Task : pasinfer
    Error: 0x80000002 - Hardware bus fault/address error
    Module posixc.library Segment 1 .text Offset 0x26F69
    Function __strtoll_StdCBase_relwrapper (0x427108E0) Offset 0x29

## Evidence

- Reproduction clients: [`first.c`](../research/evidence/issue-0029/first.c)
  (A: open, query or load a GGUF, close without expunge; library 7),
  [`first4.c`](../research/evidence/issue-0029/first4.c) (A for library 6),
  [`second.c`](../research/evidence/issue-0029/second.c) (B: load a GGUF).
  Built with the stage headers and run as two Shell commands in one boot.
- [`main-library-hang.boot.log`](../research/evidence/issue-0029/main-library-hang.boot.log):
  `main` library 6.0, A loads, B never returns.
- aros-passarela E2 evidence (`AI_context/evidence/e2/`), check
  "sequence": `Passarela ASSESS smollm` then `Passarela ASSESS piper`.
