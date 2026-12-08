"""Compare pinned tokenizer, greedy continuation, pieces and sampled logits."""
import argparse
import math
import re
from pathlib import Path


def read_trace(path):
    text = path.read_text(errors="replace")
    if "E4 RUNTIME PROBE PASS" not in text:
        raise ValueError(f"probe did not complete: {path}")
    prompts = re.findall(r"^prompt (.*)$", text, re.MULTILINE)
    steps = re.findall(
        r"^step (\d+) token=(-?\d+) chosen=([^ ]+) control=([^ ]+) piece_hex=([0-9a-f]*)$",
        text, re.MULTILINE,
    )
    if len(prompts) != 3 or not steps:
        raise ValueError(f"incomplete trace: {path}")
    return prompts, steps


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference", type=Path)
parser.add_argument("candidate", type=Path)
parser.add_argument("--atol", type=float, default=1e-3)
args = parser.parse_args()
ref_prompts, ref_steps = read_trace(args.reference)
prompts, steps = read_trace(args.candidate)
if prompts != ref_prompts or len(steps) != len(ref_steps):
    raise SystemExit("prompt tokenization or continuation length differs")
max_error = 0.0
for expected, actual in zip(ref_steps, steps):
    if expected[:2] != actual[:2] or expected[4] != actual[4]:
        raise SystemExit(f"greedy token or piece differs at step {expected[0]}")
    for left, right in zip(expected[2:4], actual[2:4]):
        error = abs(float(left) - float(right))
        if not math.isfinite(error) or error > args.atol:
            raise SystemExit(f"logit mismatch at step {expected[0]}: {left} vs {right}")
        max_error = max(max_error, error)
print(f"token_steps={len(steps)} logit_samples={len(steps) * 2} max_abs_error={max_error:g}")
