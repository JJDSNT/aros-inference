#!/usr/bin/env python3
"""Execute pinned Pestinha checkouts as external numerical reference engines."""
import argparse
import hashlib
import importlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace

import numpy as np

REVISIONS = {
    "268451f9563496adff6a321b494ae0f9b7249214",
    "9274909ddfdf8d7312c52a1692f443978f346407",
    "0bb768a2be024221ee1da62cc335362279d912d6",
}
CORE_DIGEST = "7e1ea085d0f0cb07792e58a7d7e38331a106cc533c4bc3e7426c7f464bd2b22a"
FIELDS = ("spikes", "v", "a", "ref", "p", "trace", "pool_rate", "eligibility", "learned")
PLAN = [
    ({}, 100, 0.0),
    ({"MOTION": 1, "POKE": 1}, 400, 0.0),
    ({"WORK": 1, "TYPING": 0.75}, 400, 1.0),
    ({"PLAY": 1, "SOCIAL": 0.5}, 400, -1.0),
    ({"POKE": 1}, 400, 0.0),
    ({}, 300, 0.0),
]


def digest(value):
    array = np.asarray(value)
    dtype = {"b": "u1", "f": "<f8", "i": "<i8", "u": "<u8"}[array.dtype.kind]
    return hashlib.sha256(array.astype(dtype, copy=False).tobytes(order="C")).hexdigest()


def state(brain):
    return {name: digest(getattr(brain, name)) for name in FIELDS} | {
        "tick": int(brain.time_ms),
        "rng": brain.rng.bit_generator.state,
    }


class DrawTape:
    def __init__(self, rng):
        self.rng = rng
        self.normal = []
        self.uniform = []

    def standard_normal(self, length):
        result = self.rng.standard_normal(length)
        self.normal.append(result)
        return result

    def random(self, length):
        result = self.rng.random(length)
        self.uniform.append(result)
        return result


def scenario(brain, capture=False):
    tick_fields = ("spikes", "v", "a", "ref", "p", "trace")
    tape = {name: [] for name in tick_fields}
    if capture:
        substep = brain._substep
        rng = brain.rng
        random_tape = DrawTape(rng)
        brain.rng = random_tape

        def observe():
            substep()
            for name in tick_fields:
                tape[name].append(getattr(brain, name).copy())

        brain._substep = observe

    stages = []
    for inputs, ticks, reward in PLAN:
        brain.stimulate(inputs)
        brain.step(ticks)
        brain.learn(reward, ticks / 1000, 0.5)
        if capture:
            # Underlying seed state survives the temporary observer.
            brain.rng = rng
        stages.append({
            "state": state(brain),
            "motor_hz": brain.motor_activity(),
            "poke_efficacy": brain.efficacy()["POKE"],
            "learned": brain.learned_summary(),
        })
        if capture:
            brain.rng = random_tape
    if capture:
        brain.rng = rng
        del brain._substep
        tape["normal"] = random_tape.normal
        tape["uniform"] = random_tape.uniform
    return stages, tape


def check_sparse_propagation(brain, tape, sigma):
    """Replay the previous-spike scatter with edges ordered by presynaptic ID."""
    previous_spikes = np.zeros(brain.N)
    prior_v = np.zeros(brain.Nl)
    prior_a = np.zeros(brain.Nl)
    prior_ref = np.zeros(brain.Nl, dtype=int)
    prior_gain = np.ones(brain.Ns)
    tick = visits = max_visits = 0
    max_error = 0.0

    for inputs, duration, reward in PLAN:
        brain.stimulate(inputs)
        outgoing = [np.flatnonzero(row) for row in brain.W_lif]
        for _ in range(duration):
            drive = np.zeros(brain.Nl)
            active_visits = 0
            for source in np.flatnonzero(previous_spikes):
                targets = outgoing[source]
                gain = prior_gain[source] if source < brain.Ns else 1.0
                drive[targets] += gain * brain.W_lif[source, targets]
                active_visits += len(targets)
            visits += active_visits
            max_visits = max(max_visits, active_visits)
            v = prior_v * brain.decay + drive + sigma * tape["normal"][tick]
            v[prior_ref > 0] = 0.0
            np.maximum(v, -0.5, out=v)
            firing = v >= 1.0 + prior_a
            expected_sensory = tape["uniform"][tick] < brain.s_prob
            actual_spikes = tape["spikes"][tick]
            assert np.array_equal(expected_sensory, actual_spikes[:brain.Ns])
            assert np.array_equal(firing, actual_spikes[brain.Ns:])
            v[firing] = 0.0
            max_error = max(max_error, float(np.max(np.abs(v - tape["v"][tick]))))
            previous_spikes = actual_spikes
            prior_v, prior_a = tape["v"][tick], tape["a"][tick]
            prior_ref, prior_gain = tape["ref"][tick], tape["p"][tick]
            tick += 1
        brain.learn(reward, duration / 1000, 0.5)
    assert max_error < 1e-12
    return {"max_abs_membrane_step_error": max_error, "all_spikes_equal": True,
            "mean_edge_visits_per_tick": visits / tick, "max_edge_visits": max_visits}


def persistence(module, brain, new_brain):
    # Fixed wall clock only for the standalone fixture.
    now = 1_700_000_000.0
    module.time = SimpleNamespace(time=lambda: now)
    with tempfile.TemporaryDirectory(prefix="pestinha-reference-") as directory:
        path = Path(directory) / "learning.json"
        brain.save(path)
        data = json.loads(path.read_text())
        now += 150
        restored = new_brain()
        fresh = state(restored)
        assert restored.load(path)
        recovered = state(restored)
        learned_error = float(np.max(np.abs(restored.learned - brain.learned)))
        assert learned_error <= 0.00000051
        saved_poke = np.asarray(data["efficacy"]["POKE"])
        pool = restored.pool("POKE")
        first = pool["start"]
        expected = 1 - (1 - saved_poke) * np.exp(-1.0)
        np.testing.assert_allclose(restored.p[first:first + pool["n"]], expected,
                                   atol=1e-14, rtol=0)
        for name in ("tick", "v", "a", "spikes", "ref", "trace", "pool_rate",
                     "eligibility", "rng"):
            assert fresh[name] == recovered[name], name
        data["efficacy"]["POKE"] = [1.25] * pool["n"]
        path.write_text(json.dumps(data))
        assert not restored.load(path)
        assert recovered == state(restored)
        return {"offline_seconds": 150, "fields": sorted(data),
                "max_rounding_error_learned": learned_error,
                "source_poke_efficacy": brain.efficacy()["POKE"],
                "restored_poke_efficacy": restored.efficacy()["POKE"],
                "fresh_temporal_state_retained": True, "invalid_load_atomic": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    parser.add_argument("--tape", type=Path, help="optional local NPZ of per-tick draws and states")
    args = parser.parse_args()
    root = args.checkout.resolve()
    revision = subprocess.check_output(["rtk", "proxy", "git", "-C", str(root),
                                        "rev-parse", "HEAD"], text=True).strip()
    status = subprocess.check_output(["rtk", "proxy", "git", "-C", str(root),
                                      "status", "--porcelain", "--", "pestinha"], text=True)
    core = root / "pestinha/core/nervous_system.py"
    assert not status and revision in REVISIONS
    assert hashlib.sha256(core.read_bytes()).hexdigest() == CORE_DIGEST
    sys.path.insert(0, str(root))
    module = importlib.import_module("pestinha.core.nervous_system")

    def new_brain():
        brain = module.LIFBrain(seed=7)
        brain.rng = np.random.Generator(np.random.PCG64(20261207))
        return brain

    active, independent = new_brain(), new_brain()
    clean = state(independent)
    stages, tape = scenario(active, capture=True)
    assert state(independent) == clean and not np.shares_memory(active.W, independent.W)
    replica, _ = scenario(independent)
    assert stages == replica
    assert np.any(active.learned > 0) and np.any(active.learned < 0)
    assert stages[1]["poke_efficacy"] < stages[0]["poke_efficacy"]
    packed = {key: np.asarray(value) for key, value in tape.items()}
    ticks = packed["spikes"].shape[0]
    assert ticks == 2000
    assert int(np.max(packed["ref"])) == module.T_REF
    assert bool(np.any(packed["spikes"][:, active.Ns:]))
    assert (packed["v"][packed["spikes"][:, active.Ns:] > 0] == 0).all()

    one, split = new_brain(), new_brain()
    for brain in (one, split):
        brain.stimulate({"POKE": 1, "MOTION": 1})
    one.step(400)
    split.step(100)
    split.step(300)
    assert state(one) | {"pool_rate": None} == state(split) | {"pool_rate": None}
    assert not np.array_equal(one.pool_rate, split.pool_rate)

    union = active.W_base != 0
    plastic_edges = 0
    for (channel, post), mask in active.plastic_masks.items():
        a, b = active.pool(channel), active.pool(post)
        union[a["start"]:a["start"] + a["n"], b["start"]:b["start"] + b["n"]] |= mask != 0
        plastic_edges += int(np.count_nonzero(mask))

    if args.tape:
        np.savez_compressed(args.tape, **packed)
    summary = {
        "revision": revision, "python": sys.version.split()[0], "numpy": np.__version__,
        "core_sha256": CORE_DIGEST, "ticks": ticks, "schedule": PLAN,
        "neurons": active.N, "sensory": active.Ns, "lif": active.Nl,
        "pools": len(active.pools), "base_edges": active.n_synapses,
        "plastic_edges": plastic_edges, "union_edges": int(union.sum()),
        "dense_matrix_bytes": active.W.nbytes + active.W_base.nbytes + active.W_lif.nbytes,
        "mean_spikes_per_tick": float(packed["spikes"].sum(axis=1).mean()),
        "stages": stages, "tape_sha256": {name: digest(value) for name, value in packed.items()},
        "isolation_and_replay": True, "step_partition_changes_rate_only": True,
        "sparse_replay": check_sparse_propagation(new_brain(), packed, module.NOISE_SIGMA),
        "persistence": persistence(module, active, new_brain),
    }
    print(json.dumps(summary, indent=2, sort_keys=True, allow_nan=False))


if __name__ == "__main__":
    main()
