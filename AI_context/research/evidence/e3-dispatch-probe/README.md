# E3 common dispatch probe on AROS hosted x86_64

Hypothesis: moving the synchronous ncnn and SNN/LIF paths through one private
adapter, with unchanged public vectors, preserves the E1/E2 acceptance checks.
The cross-build on the pinned E1 SDK passed. The joint guest run stopped on its
first crash. The patch is archived here for diagnosis and is inactive in the
library build.

- The first independent E1 client completed, including cross-task use, delayed
  expunge, and reload. All 20 logits match the existing independent reference.
  Maximum absolute error was 3.58e-10 for zeros and 4.17e-7 for the ramp.
- SNN passed setup, malformed input rejection and the first recurrent request.
- The nested execution of the independent ncnn client during the coexistence
  test crashed in Exec_43_RemHead from task C:inferencetest. The nested log was
  empty. The stack trace is limited to the fault address and task. Attribution
  to the adapter refactor or to an Exec/DOS lifecycle race remains open.
- The runner terminated the guest immediately. It did not observe the
  remaining SNN or mixed-backend checks.

Apply dispatch.patch to commit 04f475c in an isolated worktree to reproduce
the exact source variant. Follow [the E2 build and runner instructions](../../../../docs/build-e2.md)
with persistent guest and output directories. Use one cycle. Diagnose the
nested client launch first, then revalidate only affected paths. The original
E1/E2 acceptance records remain valid for their respective implementations.
