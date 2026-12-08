# E4 standalone runtime probe

Use llama.cpp b6500 at commit `a7a98e0fffed794396b3fbad4dcdbbc184963645`
and the QuantFactory Q4_K_M artifact pinned in the
[runtime audit](../../AI_context/research/2026-12-08-e4-runtime-audit.md).
Keep the source, model and outputs in ignored `.e4-work/`. Verify the
download SHA-256 against the audit before use.

```sh
sh tests/e4/build-runtime.sh .e4-work/llama.cpp-a7a98e0fffed794396b3fbad4dcdbbc184963645 .e4-work/host
.e4-work/host/runtime-probe .e4-work/smollm2-q4_k_m.gguf >.e4-work/host-trace.log 2>.e4-work/host-runtime.log
```

The client uses a 256-position context, a batch cap of 32 and greedy
sampling. It prints the prompt token IDs, generated token IDs, selected
and control logits, and decoded pieces as bytes. It replays the prompt
while a second context processes a different prompt against the same
model pointer. Successful replay requires exact token and sampled-logit
equality inside the same run.

Compare a second platform with `python3 tests/e4/compare.py` and the two
trace files. Token IDs and pieces must match exactly. The default absolute
tolerance for sampled logits is 0.001. Host memory reporting uses process
RSS/high-water snapshots. Guest reporting uses system free memory, whose
granularity and interpretation differ.

## AROS standalone

Apply `tests/e4/aros-static.patch` to a separate copy of the pinned
runtime source. Pass the x86_64-aros compiler prefix as the third argument
to `build-runtime.sh`. Stage `runtime-probe` as `C:e4runtime` and the
digest-verified GGUF as `SYS:e4-model.gguf` in a persistent guest copy.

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
