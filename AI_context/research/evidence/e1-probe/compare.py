"""Compare every fixture element against the preserved independent CPU run."""
import ast
import math
from pathlib import Path
import sys

def read_rows(path, reference):
    rows = {}
    for line in Path(path).read_text().splitlines():
        fields = line.split()
        if not fields or fields[0] not in {"zeros", "ramp"}:
            continue
        name = fields[0]
        if name in rows:
            raise SystemExit(f"{path}: duplicate {name} fixture")
        rows[name] = (
            ast.literal_eval(line.split(maxsplit=2)[2])[0][0]
            if reference else [float(field) for field in fields[1:]]
        )
    if set(rows) != {"zeros", "ramp"} or any(len(row) != 10 for row in rows.values()):
        raise SystemExit(f"{path}: expected two 10-logit rows")
    return rows

expected = read_rows(sys.argv[1], reference=True)
for path in sys.argv[2:]:
    actual = read_rows(path, reference=False)
    for name, golden in expected.items():
        errors = []
        for index, (value, ref) in enumerate(zip(actual[name], golden)):
            error = abs(value - ref)
            if not math.isfinite(value) or error > 1e-5 + 1e-4 * abs(ref):
                raise SystemExit(f"{path}: {name}[{index}] {value} != {ref}")
            errors.append(error)
        print(f"{path}: {name} 10/10 max_abs={max(errors):.9g}")
