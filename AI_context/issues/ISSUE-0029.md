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

## Root cause (diagnosed 2026-12-13)

The failure needs A and B to run in the **same task**. Shell commands
run inside the Shell's own process, so two commands in a row share one
task:

| Boot | Sequence (GGUF only) | Outcome |
|---|---|---|
| [h4](../research/evidence/issue-0029/holder-h4.log) | `first query` in the Shell, then `second` in the Shell | `second` ends without printing anything (stdio gone) |
| [h3](../research/evidence/issue-0029/holder-h3.log) | `first query` in the Shell, then `second` in a new process (`Run`) | passes |
| [h2](../research/evidence/issue-0029/holder-h2.log) | [`holder`](../research/evidence/issue-0029/holder.c) in a `Run` process inits the library and reads a GGUF, then `first load`, `second`, `second` in the Shell | passes |

Mechanism, from the AROS source of the pair:
1. On x86_64 a disk library's init runs in the task of its first
   opener (`rom/lddemon`, `INIT_IN_LDDEMON_CONTEXT` is 0 outside m68k).
2. inference.library links the absolute C runtime linklibs (posixc, stdc,
   stdcio through libautoinit). Its `LIBS` set opens them during init and
   keeps the bases in library globals (`PosixCBase`, `StdCBase`,
   `StdCIOBase`) until expunge; `__posixc_startup` runs in the library's
   `INIT` set too.
3. Those libraries are `pertaskbase`: an `OpenLibrary` from a task that
   already has a base returns that base (genmodule `OpenLib`, matched by
   task and `pr_ReturnAddr`). So the library's C runtime is the **first
   client program's own per-task C runtime instance**, not one of its own.
4. When that program ends, its C startup ends its runtime (exit
   functions, stdio, the exit `jmp_buf`, the restored bindings of
   `__posixc_shutdown`), but the bases stay open because the library
   holds them.
5. The next program in the same task gets those same bases again (same
   task, same return address), now shared with the library, after one
   program end and with a second program start on top. The library and
   the program then use a C runtime instance in an inconsistent state:
   lost stdio, the trap in `__strtoll_StdCBase_relwrapper`, the hangs.

A process of its own (`Run`, a GUI program, Passarela's probe in a new
process) gets new bases and is unaffected, which is why the existing
checks and long-lived clients never met it. Whether a query of an ORT
file in A really avoids the failure (boots x6, x8) is not explained;
the mechanism above does not depend on the backend.

Fix direction: inference.library must own its C runtime instance instead
of borrowing its first client's: open posixc/stdc/stdcio in a context
that belongs to the library and lives until expunge, so that no client
program's start or end touches it. No change in clients, no change to the
library's open/expunge semantics.

## Fix: the library's own C runtime context (branch `issue-0029-crt-context`)

Owner decision 2026-12-13: fix in Inference, with a C runtime context of
the library's own, independent of client lifecycles; the platform behaviour
is a separate pending item (`~/aros-sdk/notes/2026-12-13-pertaskbase-reuse-across-commands.md`).

Design ([`src/runtime/crt.c`](../../src/runtime/crt.c)):
- The library defines `PosixCBase`, `StdCBase`, `StdCIOBase` itself, so the
  linker no longer pulls the linklibs' autoinit objects (no `LIBS` entry, no
  `__posixc_startup` in the library). Checked in the link map.
- `INIT` (first, before the C++ constructors) creates the process
  `inference-runtime`, orphans it with `ChildOrphan()`, then sends it a start
  message. The process selects `NIL:` for its standard streams, opens
  posixc and adopts posixc's own stdc/stdcio bases (as AROS
  `compiler/startup/relbases.c` does), and replies.
- `EXIT` (last, after the destructors) sends a stop message; the process
  closes the bases and its `NIL:` handles, then replies under `Forbid()` and
  returns, the shutdown of bluetooth.library's event handler and Envoy's
  nipc.library supervisor. The expunging task runs again only after the
  process has left the library's code, so the segment can be unloaded.

Why the orphaning: genmodule's `pertaskbase` OpenLib falls back to the
**parent task's** base (`GetParentTaskStorageSlot`) and links the new base
to it (`oldpertaskbase`, used by posixc's `__GM_GetBaseParent`). Without
`ChildOrphan`, the runtime's posixc base was linked to the first client
program's base, which no longer survives that program: after an expunge
(`Avail FLUSH`) the next program trapped in `AllocPooled`.

Why not the async worker: `InfWorker` processes belong to a client context
(owner task, orphan detection, join by the owner); the runtime context
belongs to the library and lives from init to expunge. The message
protocol is the same shape; no request queue is needed because the process
executes no requests.

Validation experiment ([fix-f2](../research/evidence/issue-0029/fix-f2.log),
language profile): Shell commands after a model user get fresh posixc
bases (`umask` 022, no residual mark); `first query` then two `second` in
the same Shell pass; two expunges (`Avail FLUSH`) and re-inits pass; `Run`
and Shell mixed pass.

Open point measured next: calls still run in the client's task, so posixc's
internal calls to stdc resolve through the calling task's own posixc base
(see the evaluation below). Measured by the regressions of every profile and
the Passarela checks without isolation.

## Residual base after the first command (verified 2026-12-13)

[`pbase.c`](../research/evidence/issue-0029/pbase.c) prints its C runtime bases
through dos.library and the `umask` found in its posixc base, then marks the
base with `umask(0123)`; a fresh base reports the default `022` (0x12):

| Boot | Sequence (Shell unless `Run`) | Found |
|---|---|---|
| [b5](../research/evidence/issue-0029/pbase-b5.log) | P0, P1 (no library) | 022: each program a fresh posixc base |
| b5 | A queries a GGUF through inference.library, ends | 022 |
| b5 | B1, B2 in the same Shell | **0123**: A's posixc base, the same address, handed to B1 and B2 |
| b5 | R in a `Run` process, then B3 | 022 (`Run` copies the slots to a new task; B3 also 022: not explained yet) |
| [b6](../research/evidence/issue-0029/pbase-b6.log) | A in a `Run` process (library init there), then B1, B2 in the Shell | 022 |

Source of the pair, for the chain:
- `rom/dos/runcommand.c` saves and restores only `pr_ReturnAddr` around a
  command; it does not save or restore task storage (no `SaveTaskStorage` /
  `RestoreTaskStorage`). A slot written during a command stays in the Shell
  task afterwards; consecutive commands also get the same `pr_ReturnAddr`.
- genmodule `CloseLib` of a `pertaskbase` library decrements the per-task
  open count and returns early while it is not zero; only at zero does it
  rewind the slot to `oldpertaskbase`. The library's own open (made in A's
  task during library init) keeps the count above zero, so A's slot keeps
  naming A's posixc base after A ends.
- genmodule `OpenLib` accepts the slot's base when its task and
  `pr_ReturnAddr` match the caller: B gets A's base (taskopencount++).
- `posixc_startup.c` (absolute linklib) rebinds `PosixCBase->StdCBase` /
  `StdCIOBase` to the starting program's stdc/stdcio bases and restores the
  previous values at program end; its own comment notes that the task base
  may outlive the program when a library retains it. With the base shared by
  the library and successive programs, the dependent fields name the stdc
  base of whichever program started or ended last, which can be a base that
  program has already closed. posixc reaches stdc through that field (its
  relwrappers): this matches the trap in `__strtoll_StdCBase_relwrapper`.
  In b5, B1 got A's posixc base with a different stdc base than A's.

Ownership is therefore shared between the two sides, and neither is
assumed yet:
- inference.library obtains its C runtime by opening per-task libraries in
  a client's context at init and holding them (the pattern the historical
  AROS documentation warns about).
- The platform identifies a program by task and return address, and
  RunCommand keeps task storage across commands, so a per-task base that
  someone retains is reused by the next program, with dependent bases
  rebound per program.

## Evaluation of the AROS relbase/rellib mechanisms (2026-12-13)

Read in the source of the pair (genmodule `writestart.c`, `compiler/autoinit/functions.c`,
`compiler/startup/relbases.c`, `compiler/crt/stdc/malloc.c`, `compiler/crt/posixc/`),
with precedents z1, png (`pertaskbase,rellinklib`, `rellib posixc`, `rellib stdc`,
`forcebase PosixCBase`), Expat (`rellinklib`, `rellib stdc`, root base) and
jpeg.datatype (`rellib stdc`, `rellib jfif`). The historical documentation
(Wikibooks BuildSystem) records the same hazard: automatic linking of the
per-task C runtime into global libraries made them use freed memory.

Facts that decide it:
- stdc's malloc pool belongs to a program context (task plus `pr_ReturnAddr`),
  reference counted across the bases of that context, and deleted when the last
  one closes (`malloc.c`, `__init_memstuff` / `__exit_memstuff`).
- Calls into posixc do not bind the base they are given: posixc reaches stdc
  through `__aros_getoffsettable()`, the posixc base of the **calling task**
  (task storage slot). Only OpenLib/CloseLib and init set the slot.
- Root `rellib`s (Expat, jpeg.datatype) are opened in `InitLib`, in the first
  opener's task: the same situation inference.library is in today.

Consequences:
- `pertaskbase` + `rellib posixc/stdc` (z1, png) would end the reuse across
  programs: each client task gets its own instance. But every allocation the
  C runtime makes while serving a client lands in that client's pool and is
  deleted when the client closes the library. That suits z1/png, whose state
  lives per call or per stream. It does not suit Inference, whose purpose is
  state shared by independent clients and living longer than any of them:
  backend initialisation, llama.cpp/ggml and ONNX Runtime globals and thread
  pools, libstdc++ statics and emergency pool (allocated by constructors at
  library init), admission accounting, the asynchronous worker processes. The
  library's own workers and third-party pthreads would also need a base
  resolved through task storage. Rejected as the fix: it would turn this
  defect into a guaranteed one for shared state.
- A root `rellib` (Expat model) is today's situation; not a fix.
- Opening the C runtime in a process owned by the library gives the shared
  state one instance that outlives clients (malloc through the library's own
  stdc base). It is not enough alone: posixc-level calls made from a client's
  task still resolve stdc through the client's slot, so stdio and descriptor
  state created inside posixc would belong to the client. A complete fix of
  this kind runs the library's C runtime work in the library's own context.
- The reuse itself comes from the platform's program identity (task plus
  return address): two Shell commands in a row have the same identity, so a
  base retained by a library is handed to the next program. A fix there
  (stdc/posixc in AROS) would cover every library with the same pattern
  (Expat, jpeg.datatype), but it is a platform change outside this
  repository.

## Initial hypothesis (superseded by the root cause above)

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
