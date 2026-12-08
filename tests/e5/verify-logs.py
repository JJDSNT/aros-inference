#!/usr/bin/env python3
"""Check the E5 hosted overlap fixture and the independent server oracle."""
import math
from pathlib import Path
import re
import sys

out = Path(sys.argv[1])
client = (out / "overlap.log").read_text()
peer = (out / "peer.log").read_text()

if "FAIL" in client or "E5 OVERLAP COMPLETE\nrc 0" not in client:
    raise SystemExit("E5 owner fixture did not complete")
match = re.search(r"^E5 overlap cognitive=(\d+) mcp=(\d+) rates=([^ ]+) mcp=pending$", client, re.M)
if not match or match[1] == match[2]:
    raise SystemExit("missing independently correlated overlap")
expected = (7.9680851629393423, 1.9920212907348356, 1.9920212907348356)
rates = tuple(map(float, match[3].split(",")))
if len(rates) != len(expected) or not all(
    math.isclose(actual, reference, abs_tol=1e-9, rel_tol=0)
    for actual, reference in zip(rates, expected)
):
    raise SystemExit(f"SNN rates differ: {rates}")
if "test_sleep runs 1" not in peer.splitlines() or not re.search(
    r"^stopped rc 0: accepted 2 done 1 cancelled 1 timeout 0 refused 0$", peer, re.M
):
    raise SystemExit("peer did not observe exactly one invocation and one cancellation")
print("E5 overlap and independent peer oracle passed")
