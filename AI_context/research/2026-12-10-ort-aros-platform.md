# ONNX Runtime platform follow-up on AROS hosted x86_64

ISSUE-0022 · VO6/S2 · 2026-12-10

The CPU-only ORT 1.20.1 build uses the existing AROS hosted x86_64 SDK and the same offline Fixed Add graph. The native executable is a stand-alone experiment. The public inference.library ABI and ncnn implementation remain unchanged. [Build recipe](../../ports/onnxruntime/README.md)

## Isolated C++ runtime findings

- The original installed libstdc++ constructed a condition variable by clearing 768 bytes (the initial reading of 96 was the count of eight-byte words). The compiled headers report 264 bytes for the native and C++ condition variables and 248 bytes for both mutex types. The linked pthread destructor reads waiter-list fields at offsets 240 and 256. A matched pthread init/destroy control exits successfully. The original C++ control reports that it joined the worker and then traps at PC zero. Rebuilding the upstream GCC `condition_variable.cc` with the guest SDK lets the same control reach the marker after destruction and exit cleanly. [ISSUE-0025](../issues/ISSUE-0025.md)
- A standalone test prints its pre-throw marker and reaches the 12-second limit with the original libgcc. The register table was initialized only under `MD_FALLBACK_FRAME_STATE_FOR`. Reapplying the existing correction to the pinned GCC source gives the same source hash used for the E1 unwinder replacement. The rebuilt executable catches the value and verifies that unwinding executed the RAII destructor. [ISSUE-0016](../issues/ISSUE-0016.md)
- The compatibility objects isolated the failures in the historical experiment. The current port uses the rebuilt compiler and SDK installed in the central hosted application pair. Both controls passed on that pair using the normal link. [Central qualification](https://github.com/JJDSNT/aros-matter/blob/5d2fa60/AI_context/evidence/sdk-maintenance/hosted-central-recheck.txt)

## AROS environment and build

- File length, open, close, range reads with partial-transfer and EINTR handling, timing and canonical path retain the upstream POSIX implementation and use the native SDK interfaces. CPU count uses the SDK's online processor query, without a physical topology claim. Explicit affinity requests that require unavailable binding support fail clearly.
- POSIX module loading and symbol resolution return `NOT_IMPLEMENTED` in the static CPU profile. Recursive deletion and file mapping also return `NOT_IMPLEMENTED`. ORT already falls back to an owned range read for external tensors when mapping fails. Custom provider loading, recursive deletion and external tensor qualification are outside the Add control.
- Corrected an unmatched MLAS preprocessor guard for GCC 10. The earlier in-function condition already selects the ordinary AVX2 body on this compiler. The patch makes the closing brace use the same compiler condition and retains the existing dispatch and kernel bodies.
- The unchanged fixture validates signed INT64 outside the INT32 range and reuses a session for lengths one and five. The host Basic reference passed both the in-memory and path loading controls. The native path uses the same sources and tests both loading paths when linked.

## Native CPU control

ONNX Runtime 1.20.1 Basic minimal linked with the central GCC 10.5.0 and ran on the paired hosted x86_64 image. The build disables target flatc because the runtime uses checked-in generated headers. It selects the existing POSIX clock implementation and excludes libdl and section garbage collection from the static executable link. The nsync patch increases private semaphore storage from 256 to 520 bytes, retaining the upstream size check. Building its static archive without PIC removes GOTPCREL relocations that caused the hosted loader to reject the first linked executable.

Both ORT-format loading paths produced exact signed INT64 results for lengths 1 and 5 in one session per path. The executable was 13,297,792 bytes. Guest free memory decreased by 1,257,600 bytes with the buffer session live and by 1,257,472 bytes with the file session live. After release, the differences were 73,856 and 73,728 bytes. These are guest-wide snapshots taken after process startup. The short control was below the resolution of the guest CPU clock. Qualification covers static CPU execution of the reduced manifest. Full JVscribe, direct ONNX loading and integration into inference.library remain outside this result. [Native evidence](evidence/ort-aros-feasibility/native-int64.txt) · [Host reference](evidence/ort-aros-feasibility/central-controls.txt)
