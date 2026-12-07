# Pestinha reference experiment

The harness imports the existing Python implementation from a separate clean checkout. This project contains the harness and recorded observations. It does not contain Pestinha source, weights or assets.

| Checkout | Commit |
|---|---|
| mille-okws/pestinha | `0bb768a2be024221ee1da62cc335362279d912d6` |
| JJDSNT/pestinha | `9274909ddfdf8d7312c52a1692f443978f346407` |
| duOCELOT/pestinha-duOCELOT | `268451f9563496adff6a321b494ae0f9b7249214` |

Run from the aros-inference root with CPython 3.11.15 and NumPy 2.2.6. The harness expects RTK and Git. Use the explicitly selected single-thread BLAS setting for the digest checks.

```sh
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 PYTHONDONTWRITEBYTECODE=1 \
  python AI_context/research/evidence/snn-0015/reference.py /path/to/pestinha \
  --tape /tmp/pestinha-reference.npz > /tmp/pestinha-reference.json
```

The optional NPZ contains the per-tick normal and uniform draws and the observed spikes, potentials, adaptation, refractory counters, efficacy and traces. The JSON contains the schedule, exact per-array little-endian hashes, per-stage learned/temporal digests, motor rates, sparse replay checks and persistence probes. The three executions on the pinned environment produced identical JSON apart from the source commit. The recorded JSON corresponds to the original checkout. Exported draw arrays can drive a later portable C fixture independently of the NumPy PRNG. Exact hashes are reference-environment fingerprints. Test floating-point traces with explicit tolerances and discrete events against replay. The sparse replay uses original prepared weights and the previous observed state at each tick, so it checks per-step propagation but does not establish cumulative parity for a separate SNN backend.

Topology seed 7 and runtime PCG64 seed 20261207 are separate. The runtime generator is explicitly set because the original constructor leaves it unseeded. Persistence fixes wall time before saving and advances it by 150 s before loading. The stimulus schedule calls learn after each batch. The assertion for step partitioning confirms identical tick state for 400 ms versus 100 + 300 ms, with different smoothed pool output. Headless experiment only. No desktop UI or application event loop was executed.
