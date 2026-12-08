# E4 experimental language integration proposal

Use the C boundary of pinned llama.cpp as the first port candidate, with
its bundled ggml CPU backend. Keep standalone ggml as a lower-level
feasibility option. [Runtime and SDK evidence](../AI_context/research/2026-12-08-e4-runtime-audit.md)

## Architecture

- **Backend** advertises model format and optional bounded iterative
  execution. The adapter owns tokenization, sampling and decoder positions.
  Keep these choices in language-specific operations and options.
- **Model** owns immutable weights, vocabulary, metadata and backend binding.
  Add a backend-scoped file-load path so a large artifact can be read
  directly, with bounded metadata, size and arithmetic checks. Preserve
  E1/E2 byte loaders. Track model provenance and memory separately.
- **Session** owns a decoder context, KV cache, positions and any persistent
  generation state. Share weights across sessions. Start with one sequence
  per Session, short contexts, no automatic context shift and an explicit
  reset policy. The first client uses greedy sampling and a bounded prompt
  and output length.
- **Request** retains the session and owns copied input, per-operation
  controls and a bounded result stream. A generation request can yield
  after a bounded prefill slice or a decode step. Keep its position ahead
  of later requests on the same Session while allowing other ready
  sessions to run. Retain scheduler responsiveness during backend work.
- **Result** carries a typed payload, length and request-local sequence.
  A language adapter can produce bytes or token IDs. Tensors, image
  previews, PCM chunks and frame sequences can use distinct types later.
  Reserve terminal-event capacity separately from partial records.
  Copy payloads into bounded storage and free them on acknowledgment.
  Pause the producer at a safe step boundary when partial capacity runs
  out and resume on receipt. Allow cancellation or shutdown to wake a
  paused producer. Publish a single terminal snapshot after quiescence,
  with the last committed sequence and outcome.

Keep E3 signals as wake-ups and drain events from the same context.
A partial result confirms an already committed prefix. Cancellation can
leave that prefix visible. Check intent at step boundaries and use the
CPU abort callback where validated. Admit a resumable session only
when the cache and token positions match the committed prefix. If an
interrupted decode leaves ambiguous state, mark the Session reset-required.
Do not expose raw runtime buffers or ABI structs. A later backend can
introduce fence-based quiescence and different result payloads under the
same ownership rules.

## First implementation sequence after approval

1. Produce a reproducible host baseline for one licensed trained GGUF.
   Record exact model and runtime digests, tokenizer inputs and token IDs,
   greedy continuation and EOS, plus logit tolerances against the same
   pinned host runtime. Compare against the original model only as a
   separate quantization-quality check.
2. Cross-build the smallest static CPU runtime. Demonstrate bounded
   load, prefill and generation in a standalone hosted AROS executable,
   then repeat the path through a disposable disk-loaded module and
   independent client. Measure resource use and validate CRT teardown
   before moving code into inference.library.
3. Implement the language adapter behind the internal registry and add a
   bounded iterative path in the E3 scheduler. Demonstrate partial-result
   backpressure, cancellation during prefill and decode, terminal
   quiescence and two isolated sessions on a shared Model. Cover malformed
   format, incompatible quantization, allocation failure, stalled
   consumer, abandonment and expurge. Preserve the E1/E2 vectors and E3
   behavior.
4. Accept the first hosted E4 delivery on reproducible CPU generation
   through an independent SDK client and the disk-loaded library, with
   measured memory/latency and a demonstrated cleanup path. Review any
   experimental vectors before integration. Keep physical acceleration,
   Compute, agent integration and other modality implementations separate.
