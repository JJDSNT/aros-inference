# E4 standalone runtime probe

Use llama.cpp b6500 at commit `a7a98e0fffed794396b3fbad4dcdbbc184963645`
and the QuantFactory Q4_K_M artifact pinned in the
[runtime audit](../../AI_context/research/2026-12-08-e4-runtime-audit.md).
Keep the model and evidence in ignored `.e4-work/`. Verify the model SHA-256 against the audit before use. The recorded [Linux reference](../../AI_context/research/evidence/e4-host/) supplies the comparison trace.

The client uses a 256-position context, a batch cap of 32 and greedy
sampling. It prints the prompt token IDs, generated token IDs, selected
and control logits, and decoded pieces as bytes. It replays the prompt
while a second context processes a different prompt against the same
model pointer. Successful replay requires exact token and sampled-logit
equality inside the same run.

The AROS image takes `expf`, `sinf` and `cosf` from its FreeBSD msun
sources, which round some values differently from glibc. For a bit-exact
comparison with hosted AROS, build the Linux reference with
`INFERENCE_LLAMA_SIMD=off|avx2 sh tests/e4/host-reference.sh LLAMA_SOURCE
AROS_TARBALL OUTPUT`, using the patched llama.cpp tree from the project
build and the pinned `aros` archive. It links those AROS sources into the
probe. [Findings](../../AI_context/research/2026-12-12-dialogue-latency.md#host-parity-and-the-aros-libm)

Compare a second platform with `python3 tests/e4/compare.py` and the two
trace files. Token IDs and pieces must match exactly. The default absolute
tolerance for sampled logits is 0.001. Host memory reporting uses process
RSS/high-water snapshots. Guest reporting uses system free memory, whose
granularity and interpretation differ.

## AROS standalone

Build `make hosted-x86_64-language` using the [project Makefile](../../docs/build.md). It stages `C/e4runtime` alongside the library and SDK. Copy the client into a writable guest and stage the digest-verified model as `SYS:e4-model.gguf`.

```sh
python3 tests/e3/run_hosted.py --timeout 60 .e4-work/guest .e4-work/native.log \
  'FailAt 21' 'C:Stack 1048576' 'C:e4runtime >SYS:e4-trace.log SYS:e4-model.gguf'
```

Check the pass marker and compare the trace with the recorded host fixture.
The native probe reduces microbatch scratch while preserving the reference
fixture's single prefill slice.

## Disk module

Use the same SDK and the verified `unwind-dw2.o` from
[the E1 build](../../docs/build-e1.md). Build the disposable module with
`E4_MODULE_EXIT_CONTROL=1 sh tests/e4/build-module.sh SOURCE AROS_BUILD
COMPILER HOSTED_ROOT E1_UNWIND_OBJECT STAGE`. Stage
`Libs/e4probe.library` and `C/e4module`, then run
`C:e4module >SYS:e4-module.log SYS:e4-model.gguf` in a separate boot with
the command runner above. The bootstrap log must contain
`E4 DISK MODULE PASS` and the model trace must match the reference.
Running the client without arguments isolates open/expunge/reopen.

## Integrated library

Stage `Libs/inference.library` from the language profile. Compile each independent client using
the staged SDK, the AROS GCC and `-std=gnu11 -O2 -Wall -Wextra -Werror`.

| Source | Guest command | Expected final marker |
|---|---|---|
| `integration-client.c` | `C:e4integration >SYS:e4-integration.log` | `E4 INTEGRATION PASS` |
| `orphan-client.c` | `C:e4orphan` | `E4 ABANDONED FULL PARTIAL EXPUNGE PASS` |
| `cancel-client.c` | `C:e4cancel` | `E4 PREFILL CANCEL PASS` |
| `cancel-client.c` | `C:e4cancel --decode` | `E4 DECODE CANCEL PASS` |

Stage the pinned model as `SYS:e4-model.gguf` and a file containing
`garbage` as `SYS:e4-bad.gguf`. Run each command in a separate boot
using the hosted runner above. Use the production library for integration
and abandonment. Build with `INFERENCE_TEST_ALLOCATIONS=1` for the two
cancellation runs to enable the observation window from the real
decode callback. Check that the request marker precedes the return
code 2 from the matching kernel and the terminal pass marker.

### Final rejection and allocation check

Generate the synthetic fixture with
`python3 tests/e4/make-incompatible-gguf.py .e4-work/guest/e4-q4-2.gguf`.
Build the E4 library with `INFERENCE_TEST_ALLOCATIONS=1`, compile
`rejection-client.c` against that SDK, and run it as `C:e4reject`
with the pinned GGUF staged. Expect `E4 REMOVED Q4_2 REJECTED` and
`E4 GENERATION ALLOCATION ROLLBACK AND RETRY PASS`.

## Memory and admission

`memory-probe.c` loads an artifact with the backend session parameters
and reports memory by stage, load time, prefill and decode rates and
first-token latency, on Linux or AROS. Link it like `runtime-probe.c`.
`admission-client.c` exercises admission through the library vectors;
`make check-hosted-x86_64-language-admission` runs it near each memory
boundary for the selected build.
[Design and results](../../AI_context/research/2026-12-12-language-admission.md)
