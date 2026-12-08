# Integrated E4 native evidence

Use [the build and client instructions](../../../../tests/e4/README.md#integrated-library).
The final production integration test checks terminal last-sequence
metadata, exact generated IDs and byte pieces, copy-versus-receipt,
context overflow, another Session making progress while a partial is
retained, cancellation against a full slot, close and expunge. The
abandonment test holds an unacknowledged partial when the client exits.

The instrumented cancellation boots use real CPU decode. The test window
opens from the llama abort callback. Each log orders kernel entry,
client cancellation request, kernel return code 2 and the terminal pass.
The generation case proves that the first committed partial survives
cancellation of the next decode. The callback window is not a latency
measurement.

The initial trap occurred during the unmodified runtime's parallel
tensor-validation path. The local serial validation patch passed the
same operation. One scheduler retest stopped without a final marker
after loading the model. The targeted rerun used a headless boot and
additional client milestones and passed. The stalled attempt has no
established cause.

The E1, E2 and E3 client logs preserve the compatibility results.
E1 lifecycle and E2 coexistence ran in separate boots because of the
previously recorded loader fault. The E1 snapshot comparator accepted
zeros and ramp for all three ncnn paths.

The final targeted test and its [reproduction](../../../../tests/e4/README.md#final-rejection-and-allocation-check)
are recorded in `rejection.log`. It checks retired Q4_2 rejection and
injected generation allocation failure followed by successful retry.
