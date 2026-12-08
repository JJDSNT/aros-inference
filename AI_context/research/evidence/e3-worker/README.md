# Hosted x86_64 private worker and cancellation probe

The private native worker consumes the same bounded C scheduler used by the
host transition tests. The independent guest client starts a worker task,
submits one synthetic CPU-bound operation, waits until the execution adapter
has started, and cancels it from the client task. The adapter can observe the
request because it runs outside the queue semaphore. The probe then checks
terminal cancellation, releases and acknowledges the entry, and joins and
reaps the child. The guest printed `E3 WORKER CANCEL PASS`.

This test demonstrates preemption and responsiveness across two tasks with a
synthetic cooperative adapter. It does not establish ncnn interruption,
parallel backend execution or client-death safety. The probe uses Exec
signals for its test handshake. The completion transport and the library's
module hold remain to be integrated.

Use the pinned E1 AROS SDK in [the build instructions](../../../../docs/build-e1.md).
Compile and install into an existing persistent writable guest copy.

```sh
/path/x86_64-aros-gcc -std=gnu11 -Wall -Wextra -Werror -O2 \
  src/async/worker.c src/async/requests.c tests/e3/worker.c \
  -o .e3-work/guest/C/e3worker
python3 tests/e3/run_hosted.py .e3-work/guest .e3-work/worker.log \
  'FailAt 21' 'C:Stack 131072' 'C:e3worker'
```

The runner rewrites the copy's startup sequence and stops on a trap or
timeout. Check the log for the pass marker.
