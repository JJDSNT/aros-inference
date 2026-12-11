# AROS Linux hosted x86_64 extended task context

Source review against the qualified AROS revision
`cf305037adbc34dbe47cc1777f2a560eda58232d` and upstream master observed at
`4c877d05537cdaa6e67235884427b771916d8756`. The Linux x86_64 architecture
header is byte-identical at both revisions. The findings apply to
`linux-x86_64`. [Upstream context adapter](https://github.com/aros-development-team/AROS/blob/4c877d05537cdaa6e67235884427b771916d8756/arch/all-linux/kernel/cpu_x86_64.h#L199-L219)

## Existing paths

The Linux signal handler receives a `ucontext_t`. The scheduler's
`cpu_Switch` saves the interrupted task's general registers and FP
state from that frame. `cpu_DispatchContext` restores the selected
task into the live frame, and the Linux signal return resumes it.
The architecture adapter copies the 512-byte FXSAVE image in both
directions. Hosted context creation allocates the legacy area and
initializes it with FXSAVE. The x86_64 standalone path can instead size
its CPU context with CPUID, configure CR0/CR4/XCR0 and use XSAVE/XRSTOR
for x87, SSE and YMM. The shared context structure has storage
descriptors for both forms. Standalone privileged initialization
cannot run in the Linux hosted process. [Hosted scheduler](https://github.com/aros-development-team/AROS/blob/4c877d05537cdaa6e67235884427b771916d8756/arch/all-unix/kernel/kernel_cpu.c) · [Context creation](https://github.com/aros-development-team/AROS/blob/4c877d05537cdaa6e67235884427b771916d8756/arch/x86_64-all/kernel/createcontext.c) · [CPU initialization](https://github.com/aros-development-team/AROS/blob/4c877d05537cdaa6e67235884427b771916d8756/arch/x86_64-all/kernel/cpu_init.c)

An independent Linux signal probe wrote a sentinel to YMM15 and used a
direct `tgkill` syscall to take a signal with that register live. On
this host the frame contained both Linux magic values, an 832-byte
XSAVE payload, 836 bytes including the trailer, layout and present
masks of 0x7, and standard format (`XCOMP_BV=0`). The upper half of
YMM15 held the four expected words. `AT_MINSIGSTKSZ` was 1776 bytes on
this host. Actual sizes are negotiated per host.
[Linux signal ABI](https://github.com/torvalds/linux/blob/master/arch/x86/include/uapi/asm/sigcontext.h) · [Probe source](evidence/jvscribe-ort-aros/linux-signal-layout.c) · [Probe output](evidence/jvscribe-ort-aros/linux-signal-layout.log) · [Previous register and JVscribe controls](2026-12-10-jvscribe-ort-aros.md#reproducibility-failure-and-component-attribution)

## Preferred design

Extend the Linux hosted signal-context adapter to save the validated
user XSAVE payload in each task context and restore it into the signal
frame Linux already allocated. Keep allocation and layout discovery
out of the signal scheduler path. Establish the supported Linux
frame format, capacity and feature mask before task context
allocation, using an early signal probe and CPU/OS discovery. Check
the live frame on each switch against that contract. Use the existing
context ownership and deletion path. Scope new layout policy to
Linux hosted x86_64.

Treat the Linux frame envelope separately from the task snapshot.
Bound and validate magic, payload size and trailer location against the
negotiated capacity before dereferencing the trailer. Distinguish
the layout feature mask from `XSTATE_BV`, which describes the task's
present components. Preserve the destination pointer, Linux
software-reserved metadata and trailer. Restore the task's compatible
XSAVE payload and presence bits, with reserved header fields and
standard layout validated. Make the initial state of a new task
explicit, including default x87/MXCSR and absent or initialized vector
state. Avoid inheriting the creator's registers. A valid legacy host
can use the 512-byte path. An AVX-enabled host with an unsupported or
unexpected frame must surface an explicit incompatibility. Silent
fallback would repeat the corruption.

Keep the first acceptance scope to the stable user layouts actually
tested. AVX-512, PKRU and dynamically permitted state such as AMX need
specific layout and host integration validation before being declared
supported. CPUID/XCR0 alone does not establish the Linux frame contract.
Check the host thread's permissions and what happens if the frame
contract changes after boot. Sharing the same host thread and address
space matters for features that affect memory access.
[Linux dynamic XSTATE and signal stack requirements](https://docs.kernel.org/arch/x86/xstate.html) · [Linux signal save and restore implementation](https://github.com/torvalds/linux/blob/master/arch/x86/kernel/fpu/signal.c)

Copying only the upper YMM region would be smaller but would still
require correct presence bits and layout metadata, and would leave
other user state outside the saved task context. Saving live registers
with XSAVE inside the handler targets the handler's state; restoring
them there can be overwritten by the subsequent Linux signal return.
A library-level SSE restriction can protect cooperative consumers but
leaves the general task-switch defect. On this host it is useful as
the differential control that established causality.

## Impact and qualification

On the measured host, the FP payload grows by 320 bytes per task
before alignment and bookkeeping, with up to 640 extra bytes copied
per switch if both directions copy the full payload. Larger Linux
frames require independent memory and timing measurements. The
existing task exception path takes a `kb_ContextSize` snapshot on the
task stack. Audit its full-context copy, the trap adapter's
stack-local context with no separately allocated FP buffer, early
Exec tasks, boot, removal and minimum-stack tasks. Linux already
places signal frames on the active stack in the reviewed path.
Check nested signal delivery and stack headroom. Keep any signal-stack
redesign separate unless stack evidence requires it. A malformed
restore can lead to sigreturn failure, altered FP modes or cross-task
state leakage. No allocation or other unsafe host calls belong in
the signal fast path.

Acceptance should compare a live YMM sentinel under timer
preemption and voluntary yields with native Linux and unmodified
hosted controls. Include two independent task patterns, new task
initialization, x87/SSE/MXCSR, task exceptions and resumed execution,
repeated creation and removal, and legacy operation on a host without
AVX. Then replay both JVscribe fixtures with automatic MLAS dispatch
and compare scores across boots. Measure task-switch latency, stack
headroom and retained per-task bytes. Hosts with larger or changing
frames need either validated support or explicit rejection before a
support claim. No kernel change or new qualification build was made
in this investigation.
