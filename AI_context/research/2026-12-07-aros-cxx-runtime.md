# Native AROS C++ runtime findings from E1

These two findings use the retained hosted x86_64 evidence. The tested image resolves to upstream AROS `cf305037adbc34dbe47cc1777f2a560eda58232d`. The separately installed AROS GCC 10.5.0 cross compiler carried an older runtime despite reporting the same GCC version. No new runtime tests were run for this audit.

## DWARF register initialization and module frame registration

The installed libgcc aborted on an injected C++ exception before the library catch handler. Its `unwind-dw2.c` initialized the DWARF register size table only when `MD_FALLBACK_FRAME_STATE_FOR` was defined. Frame registration alone did not fix the abort.

**Existing upstream fix.** AROS commit `52bab89955adf86e6dabf16c5e3c0668439877d8` removes that guard from the affected toolchain patches, including GCC 10.5.0. The pinned hosted source already contains the corrected code. This commit is an ancestor of the tested AROS source revision. [AROS toolchain commit](https://github.com/aros-development-team/AROS/commit/52bab89955adf86e6dabf16c5e3c0668439877d8)

**Local integration.** The E1 build compiles the existing corrected libgcc file into a module-local replacement for the older installed object. The library registers its own `__eh_frame_start` at initialization and deregisters it at expunge. Its catches operate inside the module. The instrumented acceptance run demonstrated that path with an actual `std::bad_alloc` and subsequent successful inference. AROS's executable startup code describes the separate frame-registration gap for libraries. [AROS executable startup](https://github.com/aros-development-team/AROS/blob/cf305037adbc34dbe47cc1777f2a560eda58232d/compiler/autoinit/initexitsets.c) · [E1 fault logs](evidence/e1-implementation/README.md)

**Contribution opportunity.** Share the two-version fingerprint and a small disk-loadable C++ library regression with maintainers. The regression should exercise a throw and catch inside a loaded module and validate unload/reopen. A future SDK build from a verified fixed revision may remove the replacement object. A genmodule opt-in for frame registration and deregistration could avoid per-library code. Check the supported CRT/link combinations before proposing it.

## libstdc++ emergency exception pool at expunge

In the tested static libstdc++ module build, repeated empty `OpenLibrary`/expunge cycles retained **75,776 guest bytes per cycle**. Raw LoadSeg/UnLoadSeg of the same module returned to baseline. The C++ exception runtime allocates an emergency pool and exposes `__gnu_cxx::__freeres()` to release it.

**Local integration.** E1 calls the module's own `__gnu_cxx::__freeres()` from an AROS `ADD2EXIT` hook. The hook runs after the destructor sets and while dependent CRT libraries remain open. Three empty open/expunge controls then returned zero retained bytes. The pinned AROS source audit did not identify an equivalent automatic cleanup for this statically linked module configuration. That finding is scoped to the inspected sources and tested link path. [AROS lifecycle ordering](https://github.com/aros-development-team/AROS/blob/cf305037adbc34dbe47cc1777f2a560eda58232d/compiler/autoinit/functions.c) · [Before/after controls](evidence/e1-implementation/README.md)

**Contribution opportunity.** Report the empty-module test and results upstream. Evaluate a CRT or genmodule opt-in cleanup hook with a regression test. The hook should run once after that module's destructors and free only its own pool. Shared libstdc++, initialization rollback and absence of a C++ runtime need separate coverage before generalizing the hook.

Both opportunities are independent of E1 closure. This audit made no upstream edits or submissions.

Tracked separately as [ISSUE-0016](../issues/ISSUE-0016.md) and [ISSUE-0017](../issues/ISSUE-0017.md). Neither is an E1 or SNN delivery dependency.
