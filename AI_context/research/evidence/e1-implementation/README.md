# E1 implementation evidence

The [build and verification instructions](../../../../docs/build-e1.md) describe the exact build inputs, staged SDK and runner. The native image and compiler fingerprints from the [disposable proof](../e1-probe/README.md) also apply here. The build logs record the source-archive and GCC-unwinder input checks.

- `release/` contains three complete production binary cycles in one scratch guest with the logit comparison and host RSS. `instrumented/` contains the final run with private allocation faults, the guest free-memory samples, the same logit comparison and host RSS.
- `original-unwind-failure.log` records the crashed C++ exception probe before fixing the build's libgcc selection. The final runner stops early on guest trap/alert text and times out stalled runs.
- `memory-control.c` isolates raw LoadSeg/UnLoadSeg and OpenLibrary/RemLibrary/CloseLibrary with the same installed binaries. The two logs record before and after freeing the libstdc++ emergency pool.
- `session-control.c` tests independent sessions sharing a model and measures guest free memory before and after each release cycle. `dos-control.c` creates, joins and reaps three child processes without inference. The logs retain their output.

Compile the controls with the same cross GCC and add the staged SDK include directory for `session-control.c`. Install as CLI commands under the scratch image's `C` and run from the headless bootstrap Startup-Sequence with a 131,072-byte stack. The session control expects the pinned weight bytes at `SYS:mnist.bin`. No control links to the library's implementation.

| Target object | Bytes | SHA-256 |
|---|---:|---|
| Production inference.library | 1,446,056 | `7051790bae82509e25cd757be4f7d4ab311c7d71a24828d8d5d49f06188881bc` |
| Production inferencetest | 44,944 | `0f00b71e4befe9b7187b4fb452eca343c409e8581627abdf5631c9d5e83f7b85` |
| Instrumented inference.library | 1,447,104 | `30ee9ebb3bcfb598bb4b248b3e8c1e6cdae6cb3dadd27e837869a8f14bad444a` |
| Instrumented inferencetest | 46,008 | `c1c42d1aabdf5a85b852d0206c540be3b8d50e2c28ef6850f09a2f49580966ed` |
