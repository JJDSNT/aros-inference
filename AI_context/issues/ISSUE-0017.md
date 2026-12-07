# ISSUE-0017 — Optional exception-pool cleanup at AROS module expunge

Status: contribution candidate. Upstream intervention requires owner approval.

E1's local libstdc++ cleanup fixed a measured 75,776-byte guest retention per empty open/expunge cycle. The retained evidence establishes this only for the tested static C++ module configuration.

Propose a native unload/reopen regression with a raw LoadSeg/UnLoadSeg control and repeated empty OpenLibrary/RemLibrary/CloseLibrary, measuring retained memory after each cycle. Evaluate a CRT or genmodule opt-in hook after C++ destruction, before closing CRT dependencies. It should release only the owning module's pool. Cover no C++ runtime, partial initialization rollback, two modules with independent pools and shared-runtime builds before proposing a default or behavior change. See the [runtime audit](../research/2026-12-07-aros-cxx-runtime.md).
