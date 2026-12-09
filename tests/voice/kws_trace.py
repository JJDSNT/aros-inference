"""Summarize the optional native request trace using nearest-rank percentiles."""

import argparse
from collections import Counter
import math
from pathlib import Path


def distribution(values):
    ordered = sorted(values)
    if not ordered:
        return "n=0"
    cutoffs = [ordered[math.ceil(len(ordered) * fraction) - 1] for fraction in (0.5, 0.95, 0.99)]
    return f"n={len(ordered)} p50={cutoffs[0]} p95={cutoffs[1]} p99={cutoffs[2]} max={ordered[-1]}"


def fields(line):
    return {word.split("=")[0]: int(word.split("=")[1]) for word in line.split()[1:]}


def summarize(path):
    rows, dumps = [], []
    with path.open(errors="replace") as stream:
        for line in stream:
            if line.startswith("INFTRACE "):
                rows.append(fields(line))
            if line.startswith("INFTRACE_END "):
                dumps.append(fields(line))
    if not rows or sum(end["count"] for end in dumps) != len(rows) or any(end["dropped"] for end in dumps):
        raise ValueError("incomplete trace")

    kws = [row for row in rows if row["op"] == 1]
    print(path.name)
    for name, begin, end in (
        ("admission_to_observed", "admit", "seen"),
        ("ready_queue", "admit", "dispatch"),
        ("dispatch_to_gate_attempt", "dispatch", "wait"),
        ("backend_gate_wait", "wait", "acquired"),
        ("backend_held_wall", "acquired", "finish"),
        ("result_to_publish", "finish", "publish"),
        ("publish_to_observed", "publish", "seen"),
        ("backend_task_cpu_sample", "cpu0", "cpu1"),
    ):
        values = [row[end] - row[begin] for row in kws]
        if any(value < 0 for value in values):
            raise ValueError(f"invalid timestamp order in {name}")
        print(f"{name}_us {distribution(values)}")
    print("ready_including_admitted", dict(sorted(Counter(row["ready"] for row in kws).items())))
    print("ready_after_dispatch", dict(sorted(Counter(row["rest"] for row in kws).items())))

    generation = [row for row in rows if row["op"] == 16]
    if generation:
        for name, token_field in (("prefill", "prefill"), ("decode", "tokens")):
            slices = [row for row in generation if row[token_field]]
            print(f"generation_{name}_tokens", dict(sorted(Counter(row[token_field] for row in slices).items())))
            print(f"generation_{name}_hold_us", distribution([row["finish"] - row["acquired"] for row in slices]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path, nargs="+")
    args = parser.parse_args()
    for log in args.logs:
        summarize(log)
