# ISSUE-0016 — AROS C++ exception regression for loaded modules

Status: contribution candidate. Upstream intervention requires owner approval.

AROS upstream already corrected DWARF register table initialization. The E1 cross compiler used an older installed libgcc and the experimental library supplies the fixed object and module-local frame registration. Preserve that distinction when reporting the issue.

Propose an x86_64 hosted regression with a disk-loadable C++ module and independent C client. Within the module, throw and catch std::bad_alloc across two frames with an RAII destructor and return a checked C status. Check reload after deferred expunge and final close. Compare SDK archive fingerprints and exercise the stock updated SDK before proposing any implementation change. Evaluate opt-in frame registration in genmodule or the native CRT, limited to the module's own unwind registry. See the [runtime audit](../research/2026-12-07-aros-cxx-runtime.md).

A standalone hosted x86_64 ORT platform control reproduced the installed libgcc failure independently of a loadable module. It printed its pre-throw marker and reached the 12-second boot limit. The same executable configuration with the corrected register-table object caught the exception and verified its RAII destructor. This needs no module-local frame registration in the executable. A distinct libstdc++ layout mismatch is tracked as [ISSUE-0025](ISSUE-0025.md).
