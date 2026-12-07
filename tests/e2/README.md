# E2 host conformance

The C engine and the synthetic fixture are original MIT-licensed project code. The Pestinha credit is for the external GPL-3.0 behavioral reference and its LIF core. The host adapter builds a descriptor in process from a separate checkout. It does not vendor the original engine, topology, assets, generated model or trace dumps.

From the repository root, compile with FP contraction disabled and without fast-math.

```sh
cc -std=c11 -O2 -ffp-contract=off -Wall -Wextra -Werror -pedantic \
  src/snn/lif.c tests/e2/synthetic.c -lm -o /tmp/inference-lif-synthetic
/tmp/inference-lif-synthetic

cc -std=c11 -O2 -ffp-contract=off -Wall -Wextra -Werror -pedantic -shared -fPIC \
  src/snn/lif.c -lm -o /tmp/libinference-lif-e2.so
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 PYTHONDONTWRITEBYTECODE=1 \
  python tests/e2/pestinha_host.py /tmp/libinference-lif-e2.so \
    /path/to/pinned/pestinha /tmp/pestinha-reference.npz
```

Generate the tape using the [pinned external reference](../../AI_context/research/evidence/snn-0015/README.md), which records CPython and NumPy versions. The host comparison verifies the array digests before use. The C session receives only inputs, per-tick draws and reward commands. It advances its own state, and the test compares every tick to the reference. Spikes and refractory counters must match exactly. The maximum absolute error across continuous state and batched outputs must be at most 1e-11 in this FP64 fixture. The synthetic C test also exercises internal seeded RNG replay, signed recurrence, reset, bounded tick batching, session isolation and learned-only blob round-trip and rejection. The saved format is still private.

Tested host measurements include requested session bytes, the built C descriptor size with host alignment, and mean elapsed time around the tick call including ctypes overhead and supplied-draw validation. No native AROS runtime timing has been measured. Subsequent tests should add target memory accounting, sustained workloads and adverse spike density.
