# E1a viability report

## Recommendation

Use ncnn 20250503 as the proposed initial CPU backend for x86_64 AROS, with the measured FP32 configuration and a bounded model artifact contract. The Linux and hosted AROS executions agree with the independent model reference, and the hosted execution uses a disk-loaded module and a distinct client. This supports reviewing the backend choice and closing the viability phase of ISSUE-0002. Keep scalar C as the fallback if the final runtime cannot safely bound model loading or handle allocation failures outside the hooks. Review the [experimental contract](../../docs/experimental-contract.md) before starting ISSUE-0014.

## Numerical and operational evidence

The fixture converter checks the source SHA-256, maps the original trained CNTK CNN to seven enabled ncnn layer types, and exports FP32 weights without quantization. The two inputs and the original-model logits are reused from the preserved ONNX Runtime run. The comparison uses every finite logit and the previously documented tolerance.

| Execution | Zero fixture | Ramp fixture | Largest absolute difference |
|---|---:|---:|---:|
| Linux ncnn | 10/10 | 10/10 | 4.17 × 10⁻⁷ |
| AROS hosted x86_64 ncnn via Exec library vector | 10/10 | 10/10 | 4.17 × 10⁻⁷ |

The guest client's binary links only its own SDK dependencies and calls the generated vector through the base from `OpenLibrary`. The first library variant exercised a C++ global containing a heap-backed vector. The second variant ran the trained model through ncnn in the same module structure. Both recorded construction, destruction and construction on reopen. Each test opened the same base twice, attempted explicit removal, observed `LIBF_DELEXP`, closed one open and invoked the vector while the base remained valid. The final close removed the base, and a fresh open was exercised and expunged. The test used two opens by one client task. Independent task concurrency and a final inference handle hierarchy remain E1 acceptance work.

In Linux and AROS, each of the nine tracked execution allocation sites was failed once. All nine returned errors, left zero tracked bytes, and allowed retry. The requested-byte peak was 34,508 bytes in both successful fixtures. The host rejected a truncated weights file through the file reader. This leaves general malformed graph handling, model-load OOM, C++ allocations outside the hooks, total guest peak memory, timing and repeated separate client tasks to test. No model data or binary is bundled. The target archive is 967,582 bytes, the unstripped test library 1,654,416 bytes, the independent client 34,240 bytes, and the two converted model files total 24,414 bytes.

## Native build findings

The guest image's genmodule requires its matching `aros/symbolsets.h` and explicit `libautoinit.a` for generated lifecycle helper symbols. The first full archive produced an ELF relocation type 42, rejected by the AROS loader. Disabling assembler relaxation alone left type 9 GOTPCREL relocations and the module still failed to open before library init. Disable ncnn PIC and compile the target sources with `-fno-pic -fno-pie -Wa,-mrelax-relocations=no` for this SDK and loader combination. The final relocation inventory contained only types supported by the inspected loader. Reduced FP32 compilation also required disabling INT8 and BF16 switches. With INT8 enabled, the reduced layer set omitted GEMM symbols referenced by x86 convolution.

The runtime configuration uses ncnn BSD-3-Clause and includes its zlib-licensed `sse_mathfun.h`, confirmed in compiler dependencies. It links SDK libraries for Exec autoinit, standard C and POSIX calls plus GCC runtime and libstdc++. Retain the applicable AROS SDK archive notices and confirm the GCC/GCC Runtime Library Exception coverage for the exact distributed toolchain files. The converter runs separately with ONNX and NumPy. Carry the upstream Apache-2.0 model provenance and review redistribution notices before shipping weights. CPU inference needs no accelerator firmware.

The m68k compiler defines `__BYTE_ORDER__` and `__ORDER_BIG_ENDIAN__` while ncnn 20250503 checks `__BIG_ENDIAN__`. In the generic feasibility tree, adding `-D__BIG_ENDIAN__=1` exposes the swap calls in preprocessed model-reader source and compiles the object. Prefer a target-byte-order build configuration with explicit byte-order tests. No m68k inference or decoding was executed. Keep this work outside the critical path for x86_64.

## Implementation entry criteria for review

- Keep ncnn behind an internal adapter, with a fixed, validated FP32 artifact contract for E1. Validate bounds before backend parsing and distinguish unsupported graphs, invalid bindings, resource exhaustion and execution failures.
- Use the matching native SDK generation/linking path and preserve the verified relocation configuration. Measure total memory and lifecycle behavior with separate tasks and implement allocation rollback for model, session and execution.
- Demonstrate E1 through the final SDK client, trained model and production-named library. Retain synchronized inference and the internal Request boundary, with optional asynchronous and generative evolution.

[Source audit](2026-12-07-e1-source-audit.md) · [Reproduction and raw evidence](evidence/e1-probe/README.md)
