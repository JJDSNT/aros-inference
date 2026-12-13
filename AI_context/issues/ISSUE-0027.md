# ISSUE-0027 — Count backend allocations before the weights in memory admission

Status: registered by the owner, 2026-12-13, as an improvement. Not
scheduled; it does not block KITTY.

## Finding

Admission compares the model's contiguous need with the largest free
block. llama.cpp makes other allocations (about 22 MB for Qwen2.5 0.5B
scalar) before the weight buffer, and they come out of that same block.
In a 1 GiB hosted guest the largest block was 507.6 MB against 485.5 MB of
tensors: admission accepted and the load failed with `INF_NO_MEMORY`. The
failure was controlled. Details:
[admission research, 2026-12-13 finding](../research/2026-12-12-language-admission.md).

## Hypothesis and pass criteria

Adding a measured margin for the pre-weight allocations to the contiguous
estimate makes admission refuse loads that cannot succeed, without refusing
the loads that pass today.

- The 0.5B scalar profile in a 1 GiB guest with a Zune window open is refused
  by admission with the expected status, before any load.
- The existing admission, reuse and dialogue checks still pass, scalar and
  AVX2.
- The margin comes from measurement per backend configuration, not a guess,
  and is recorded with its evidence.
