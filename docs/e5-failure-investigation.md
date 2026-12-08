# E5 follow-up — nested coexistence and Workbench language admission

The maintainer accepted the E5 composition evidence and requested separate
causal checks before final E5 acceptance. Neither fault involves agents or
MCP. The probes use the same inference.library E4 binary from the accepted
agents baseline, SHA-256
`a524c174bda33d61dd161ed7a6f42933dc0810c2d5a31bd6b6a656b6d6ce62ee`.
The hosted kernel/SDK is `cf305037adbc34dbe47cc1777f2a560eda58232d`.
No backend, agent or MCP implementation was changed.

## Nested ncnn/SNN trap

The pre-E5 E2 control and E5 both trapped at `Exec_43_RemHead+3`. In the
E5 capture, RIP minus the kernel text base is `0xd4e3`, and the list
argument RDI is at the faulting task plus `0x160` (352 bytes). The
instruction dereferences the loaded list head in RAX, which was zero.

The archived ncnn executable contains incompatible AROS startup code.
Disassembly of its `__startup_fromwb` checks `Process.pr_CLI` at
`+0x260` and approaches the message port at `+0x130`. The image-matched
client uses `+0x1e0` and `+0xb0`, respectively. The archived startup's
Workbench branch reaches the list at `+0x160`; the running image's
initialized DOS list is at `+0xe0`, observed in the live matched child.
The archived startup can take the Workbench path by reading a different
field in a CLI process. It then passes an address outside the process's
actual message port. A zero head at that location is consistent with
the wrong address and does not require corruption of the valid list.

The compiler's implicit SDK and the image SDK select different
`startup.o` files. The implicit SDK has `tc_SpinLock` in its Task layout
and the image SDK does not. The prior report's +352 measurement was a
client-side layout measurement. It did not verify the layout of the
booted image. This follow-up verifies the linked CRT's two offsets and
the image's live list address separately.

| Control with the same inference library and weights | Result |
|---|---|
| Archived ncnn client nested in the SNN client, fresh headless guests | Two of two trap at the same relative PC with faulting list at task +352. |
| Same ncnn source rebuilt with the image SDK, original SNN parent | Two of two pass. Both SNN sessions remain live and the nested ncnn result matches all 20 reference logits. |
| Both clients rebuilt with the image SDK and corrected builder flags | Pass in a separate headless boot; SNN learning, reset, persistence, isolation and release pass. Nested ncnn matches all 20 logits. |
| Matched diagnostic child with launch/stack controls | Direct nested, nested script default, and nested script with explicit 128 KiB all pass. The direct case already has a 128 KiB stack and the live list at +224. This does not support a stack-size fix. |
| Archived ncnn binary launched independently with SNN sessions held | One hosted control passes. A successful path of a mismatched executable does not qualify that binary. |

The fix belongs in inference's native client build/staging. Both E1/E2
example clients now explicitly pass the image Developer directory as
`--sysroot`. Header and library search paths alone do not select the
matching startup/runtime objects. Restage the clients rather than use
the archived binaries. No AROS kernel or inference backend change is
needed for the reproduced case.

Reproduce by staging the confirmed E4 library and both freshly built
clients, then using the existing E2 verifier with `--snn-only`, a new
guest directory, the pinned MNIST weights and synthetic LIF artifact.
Use `objdump -d --disassemble=__startup_fromwb` on the two executables
to compare their startup loads. The context-sensitive archived failure
is retained in the evidence directory, not a supported build profile.
[Historical E2 control](../AI_context/research/evidence/e3-dispatch-control/README.md)

## Workbench second language session

The pre-E5 v4 binary already checks `AvailMem(0) < 64 MiB` before allocating
a language Session. The model budget and maximum of two live sessions
are separate checks. A paired probe logs status, total free bytes and
largest free block. Only the guest RAM setting changes between the two
Workbench configurations.

| Workbench RAM | Before second: total free / largest | Second Session | Control |
|---|---:|---|---|
| 256 MiB | 64,765,216 / 26,431,056 B | `INF_NO_MEMORY` (4), NULL handle | Free amounts unchanged on refusal. Release the first Session and retry: success. |
| 320 MiB | 131,874,816 / 100,015,760 B | `INF_OK` | Release both Sessions and retry: success. Full E4 integration also passes on this Workbench configuration. |

At 256 MiB the measured total is below 67,108,864 bytes, identifying the
early admission guard. The second Session completed in the previously
qualified 256 MiB headless profile and in the 320 MiB Workbench
control. Neither an allocation attempt inside llama.cpp nor a new
E5 regression is needed to explain the observed refusal. Keep the guard.
Document tested profiles and error semantics rather than assign a
universal Workbench minimum.

Reproduce using `tests/e5/language-memory.c` compiled against the
matched E4 SDK and `language-memory.script` with the hosted AROS
runner. Stage the probe as `langmem` alongside inference.library
and `e4-model.gguf`; set guest RAM in the scratch
`boot/linux/AROSBootstrap.conf`. Use independent boots and the same
model digest from [the E5 qualification](e5-qualification.md).

## Independence and disposition

The nested trap concerns the client's linked AROS startup layout
before normal inference, and reproduces with a pre-language E2 library.
The second issue is a deliberate language memory-admission refusal
returned by the E4 library. The A/B controls vary separate factors
and provide no evidence of a shared cause. E5's approved composition
evidence is unchanged. The matched coexistence run and explicit
Workbench control were accepted as part of the hosted E5 delivery.
Cross-SDK and image compatibility, platform and lifecycle qualifications
remain open.

[Raw hosted A/B and memory logs](../AI_context/research/evidence/e5-failures/)
