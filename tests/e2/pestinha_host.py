#!/usr/bin/env python3
"""Validate autonomous C trajectories against the external Pestinha oracle."""
import argparse
import ctypes as ct
import hashlib
import importlib
import json
from pathlib import Path
import sys
from time import perf_counter_ns

import numpy as np

REFERENCE = Path(__file__).resolve().parents[2] / "AI_context/research/evidence/snn-0015"
sys.path.insert(0, str(REFERENCE))
from reference import CORE_DIGEST, PLAN, digest

U8, U16, U32, U64, F64 = ct.c_uint8, ct.c_uint16, ct.c_uint32, ct.c_uint64, ct.c_double
P = ct.POINTER


class Sensor(ct.Structure):
    _fields_ = [("channel", U16), ("probability", F64), ("depression", F64), ("recovery", F64)]


class Neuron(ct.Structure):
    _fields_ = [("leak", F64), ("adapt_decay", F64), ("adapt_increment", F64)]


class Edge(ct.Structure):
    _fields_ = [("target", U16), ("slot", U16), ("base", F64), ("modulation", F64)]


class Plastic(ct.Structure):
    _fields_ = [("channel", U16), ("sign", F64)]


class Model(ct.Structure):
    _fields_ = [("identity", U64), ("sensors", U16), ("neurons", U16), ("channels", U16),
                ("pools", U16), ("slots", U16), ("edge_count", U32),
                ("sensor", P(Sensor)), ("neuron", P(Neuron)), ("offset", P(U32)),
                ("edge", P(Edge)), ("plastic", P(Plastic)), ("pool", P(U16)),
                ("pool_size", P(U16)), ("sigma", F64), ("trace_decay", F64),
                ("read_tau", F64), ("eligibility_tau", F64), ("minimum", F64),
                ("maximum", F64), ("refractory_ticks", U16)]


class View(ct.Structure):
    _fields_ = [("spikes", P(U8)), ("ref", P(U16)), ("v", P(F64)), ("a", P(F64)),
                ("p", P(F64)), ("trace", P(F64)), ("rates", P(F64)),
                ("eligibility", P(F64)), ("learned", P(F64)), ("tick", U64)]


def as_model(brain, module):
    channels = {name: i for i, name in enumerate(brain.sensory_names)}
    pool = np.argmax(brain.onehot, axis=1)
    plastic = {}
    slots = []
    for channel in brain.sensory_names:
        a = brain.pool(channel)["start"]
        for post, sign in zip(brain.plastic_posts, brain.post_sign):
            b = brain.pool(post)["start"] - brain.Ns
            mask = brain.plastic_masks[channel, post]
            slot = len(slots)
            slots.append(Plastic(channels[channel], sign))
            for i, j in zip(*np.nonzero(mask)):
                plastic[a + i, b + j] = (slot, mask[i, j])

    offsets, edges = [0], []
    for source, row in enumerate(brain.W_base[:, brain.Ns:]):
        for target in range(brain.Nl):
            if row[target] or (source, target) in plastic:
                slot, modulation = plastic.get((source, target), (65535, 0))
                edges.append(Edge(target, slot, row[target], modulation))
        offsets.append(len(edges))

    sensors = [Sensor(pool[i], brain.s_rate[i] * .001, brain.s_d[i], brain.s_rec[i])
               for i in range(brain.Ns)]
    neurons = [Neuron(*params) for params in zip(brain.decay, brain.adapt_decay, brain.adapt_b)]
    arrays = ((Sensor * len(sensors))(*sensors), (Neuron * len(neurons))(*neurons),
              (U32 * len(offsets))(*offsets), (Edge * len(edges))(*edges),
              (Plastic * len(slots))(*slots), (U16 * len(pool))(*pool),
              (U16 * len(brain.pool_sizes))(*brain.pool_sizes.astype(int)))
    model = Model(7, brain.Ns, brain.Nl, len(channels), len(brain.pools), len(slots),
                  len(edges), *arrays, module.NOISE_SIGMA, module.TRACE_DECAY,
                  module.READ_TAU, module.ELIGIBILITY_TAU, module.LEARN_MIN,
                  module.LEARN_MAX, module.T_REF)
    return model, sum(ct.sizeof(array) for array in arrays) + ct.sizeof(model)


def load_api(path):
    lib = ct.CDLL(str(path.resolve()))
    s = ct.c_void_p
    funcs = {
        "lif_create": (ct.c_int, [P(Model), U64, P(s)]),
        "lif_destroy": (None, [s]),
        "lif_session_bytes": (ct.c_size_t, [s]),
        "lif_set_input": (ct.c_int, [s, P(F64), ct.c_size_t]),
        "lif_tick": (ct.c_int, [s, P(F64), P(F64)]),
        "lif_publish_rates": (ct.c_int, [s]),
        "lif_reward": (ct.c_int, [s, F64, F64, F64]),
        "lif_view": (None, [s, P(View)]),
    }
    for name, (ret, args) in funcs.items():
        fn = getattr(lib, name)
        fn.restype, fn.argtypes = ret, args
    return lib


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("checkout", type=Path)
    parser.add_argument("tape", type=Path)
    args = parser.parse_args()
    root = args.checkout.resolve()
    assert hashlib.sha256((root / "pestinha/core/nervous_system.py").read_bytes()).hexdigest() == CORE_DIGEST
    sys.path.insert(0, str(root))
    module = importlib.import_module("pestinha.core.nervous_system")
    brain = module.LIFBrain(seed=7)
    brain.rng = np.random.Generator(np.random.PCG64(20261207))
    model, model_bytes = as_model(brain, module)
    lib = load_api(args.library)
    session = ct.c_void_p()
    assert lib.lif_create(ct.byref(model), 7, ct.byref(session)) == 0
    view = View()
    peak = {name: 0.0 for name in ("v", "a", "p", "trace", "rates", "eligibility", "learned")}
    tick, elapsed = 0, 0
    size = dict(v=model.neurons, a=model.neurons, p=model.sensors,
                trace=brain.N, rates=model.pools, eligibility=model.channels, learned=model.slots)

    def compare(name, expected):
        got = np.ctypeslib.as_array(getattr(view, name), shape=(size[name],))
        peak[name] = max(peak[name], float(np.abs(got - expected).max()))

    expected = json.loads((REFERENCE / "expected.json").read_text())
    try:
        with np.load(args.tape) as archive:
            normal, uniform = (archive[name] for name in ("normal", "uniform"))
            tape = {name: archive[name] for name in ("v", "a", "p", "trace", "ref", "spikes")}
            for name, data in (("normal", normal), ("uniform", uniform), *tape.items()):
                assert digest(data) == expected["tape_sha256"][name], name
            for inputs, count, reward in PLAN:
                levels = (F64 * model.channels)(*(inputs.get(name, 0) for name in brain.sensory_names))
                assert lib.lif_set_input(session, levels, model.channels) == 0
                for _ in range(count):
                    noises = normal[tick].ctypes.data_as(P(F64))
                    draws = uniform[tick].ctypes.data_as(P(F64))
                    start = perf_counter_ns()
                    status = lib.lif_tick(session, noises, draws)
                    elapsed += perf_counter_ns() - start
                    assert status == 0
                    lib.lif_view(session, ct.byref(view))
                    assert view.tick == tick + 1
                    for name, length in (("spikes", brain.N), ("ref", model.neurons)):
                        np.testing.assert_array_equal(
                            np.ctypeslib.as_array(getattr(view, name), shape=(length,)), tape[name][tick])
                    for name in ("v", "a", "p", "trace"):
                        compare(name, tape[name][tick])
                    tick += 1
                assert lib.lif_publish_rates(session) == 0
                assert lib.lif_reward(session, reward, count * .001, .5) == 0
                brain.stimulate(inputs)
                brain.step(count)
                brain.learn(reward, count * .001, .5)
                lib.lif_view(session, ct.byref(view))
                for name, value in (("rates", brain.pool_rate), ("eligibility", brain.eligibility),
                                    ("learned", brain.learned.ravel())):
                    compare(name, value)
        assert tick == expected["ticks"] and max(peak.values()) <= 1e-11
        print(json.dumps({"ticks": tick, "spikes_and_refractory_exact": True,
                          "max_absolute": peak, "model_descriptor_bytes": model_bytes,
                          "session_bytes": lib.lif_session_bytes(session),
                          "host_ns_per_tick_including_ctypes_call": elapsed / tick}, indent=2))
    finally:
        lib.lif_destroy(session)


if __name__ == "__main__":
    main()
