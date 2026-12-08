# Build and verify E2

Use the pinned hosted x86_64 AROS SDK, GCC source and ncnn archive from [E1](build-e1.md). The current tree stages the latest experimental library and two independent E1/E2 clients. The E1 and E2 version requirements and vector positions remain available.

Keep the build, guest copy and acquired inputs in ignored `.e2-work/`. The repository holds generators, code, checksums and evidence. It excludes third-party archives, model weights, SDK binaries, generated tapes and copied AROS images.

```sh
mkdir -p .e2-work/inputs .e2-work/build
# Acquire the pinned ncnn archive and generate mnist.bin using docs/build-e1.md.
python3 tests/e2/make_model.py .e2-work/inputs/synthetic.lif
scripts/build-e1.sh .e2-work/inputs/ncnn-20250503.tar.gz /path/x86_64-aros \
  /path/bin/linux-x86_64 .e2-work/build
python3 scripts/verify-e1.py /path/bin/linux-x86_64/AROS .e2-work/build/stage \
  .e2-work/inputs/mnist.bin .e2-work/native-evidence \
  --snn-model .e2-work/inputs/synthetic.lif --guest-dir .e2-work/guest --snn-only
```

Use new guest and evidence-directory names for a new run. The runner copies the image rather than editing the SDK installation. With `--snn-only`, the runner loads both clients from disk during the coexistence test and compares the nested ncnn logits against the existing independent fixture. Use a separate boot for the standalone E1 lifecycle test. The historical combined sequence can fault on this image. [Hosted control evidence](../AI_context/research/evidence/e3-dispatch-control/README.md) The SNN client uses the original MIT synthetic topology, has no Pestinha dependencies, and checks capability matching, allocation-free advances, reward, reset and learned-only blob behavior. While SNN sessions are live it invokes the independent ncnn CLI and the runner compares its logits separately. The external Pestinha project is credited for the behavioral reference used in the autonomous host trajectory tests, which are reproducible independently of the guest. [Host validation](../tests/e2/README.md)

## Experimental artifact and persistence encoding

`LIFM` v1 serializes topology as little-endian integers and binary64 values. The first eight bytes are magic and version. Seven u32 values specify sensor, LIF neuron, channel, pool, plastic coefficient and edge counts, followed by the refractory duration. Six binary64 values follow for noise, trace decay, readout time constant, eligibility time constant and the minimum and maximum learned coefficients. Arrays are serialized in this order.

- Sensors contain channel u32 and three binary64 values for full-intensity probability, depression and per-tick recovery.
- Neurons contain three binary64 values for membrane leak, adaptation decay and spike adaptation increment.
- Outgoing offsets are u32. Each edge contains target and plastic slot u32 and binary64 base and modulation values. Slot 65535 marks a fixed edge.
- Plastic coefficients have channel u32 and binary64 sign. Pool mappings and pool sizes are u32.

The loader bounds artifact and record lengths before allocation, then validates topology and finite numeric domains. The current parser limits sensors and LIF neurons to 512 each, plastic coefficients to 4,096 and edges to 65,536.

`LIFL` v1 uses an eight-byte magic/version, FNV-1a 64-bit identity of the complete supplied model artifact, then binary64 sensory efficacies and learned coefficients. All fields are little endian. The model identity checks accidental mismatches and provides no cryptographic authenticity. The application owns durable storage and atomic file replacement. Loading the blob updates learning only. It does not resume a trajectory or restore RNG state.

Calls are task-affine and serialized by the library. `InfLoadModel` accepts the explicit backend or `INF_BACKEND_AUTO`, optionally with one `INF_TAG_REQUIRED_CAPS` entry followed by `TAG_DONE`. Selection precedes loading. Any failure from the selected backend stops the operation. A session retains its selected model and backend across calls. Default SNN seed is zero, and reset can supply a new seed. Temporal requests use 1–400 ticks of one millisecond, publish rates after advancement and optionally apply reward for future ticks. No plugin, cross-backend migration or asynchronous execution is part of this interface.
