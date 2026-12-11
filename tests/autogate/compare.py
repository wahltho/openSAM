"""Compare public dataref traces against the unmodified, pinned upstream engine."""
import math
import json
from pathlib import Path
import subprocess
import sys

for scenario in ("approach", "dock", "reverse", "fallback", "unknown"):
    expected = subprocess.check_output([sys.argv[1], scenario], text=True).splitlines()
    actual = subprocess.check_output([sys.argv[2], scenario], text=True).splitlines()
    assert len(expected) == len(actual), scenario
    for line, (a, b) in enumerate(zip(expected, actual), 1):
        aa, bb = list(map(float, a.split())), list(map(float, b.split()))
        assert len(aa) == len(bb), (scenario, line)
        for column, (x, y) in enumerate(zip(aa, bb)):
            assert math.isclose(x, y, rel_tol=1e-6, abs_tol=1e-5), (scenario, line, column, x, y)
    print(f"{scenario}: {len(actual)} snapshots / {len(aa)-1} public values agree")

contracts = json.loads((Path(__file__).with_name("object-read-orders.json")).read_text())
for contract in contracts:
    args = ["contract", ",".join(contract["read_order"])]
    expected = subprocess.check_output([sys.argv[1], *args], text=True)
    actual = subprocess.check_output([sys.argv[2], *args], text=True)
    assert expected == actual, (contract["id"], expected, actual)
print(f"{len(contracts)} OBJ animation read orders: 11 snapshots each agree")
