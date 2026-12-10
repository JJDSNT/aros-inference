# ISSUE-0025 — Hosted x86_64 SDK condition-variable layout mismatch

Status: resolved with the qualified central hosted x86_64 SDK. Observed in the GCC 10.5.0 cross compiler paired with the AROS hosted image and Developer SDK from `cf305037adbc34dbe47cc1777f2a560eda58232d`. A standalone executable reproduces the fault with no ONNX Runtime code.

The guest headers report 264 bytes for both `pthread_cond_t` and `std::condition_variable`, and 248 bytes for both mutex types. The constructor from the installed static libstdc++ clears 768 bytes (96 eight-byte words). The linked pthread implementation accesses the waiter list at offsets 240 and 256. The C++ test notifies and joins a worker, then traps at PC zero before returning from destruction. Direct initialization and destruction through the matched pthread API passes.

Building the pinned GCC `condition_variable.cc` with the guest Developer sysroot and linking the object ahead of libstdc++ lets the same test exit cleanly. This is evidence of a mismatch in the tested toolchain and sysroot combination. The coherent compiler/SDK pair was rebuilt and qualified with a native constructor, join and destruction control. The port now uses its normal runtime archives. [Root cause and closure](https://github.com/JJDSNT/aros-matter/blob/5d2fa60/AI_context/issues/ISSUE-0018.md)

The standalone unwind timeout is a separate installed libgcc issue. The known register-table correction lets the same executable catch an exception and run its RAII destructor. [ISSUE-0016](ISSUE-0016.md) · [ORT build recipe](../../ports/onnxruntime/README.md)
