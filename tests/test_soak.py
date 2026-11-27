#!/usr/bin/env python3
"""Unit checks for tools/soak.py helpers. Usage: test_soak.py <repo-root>. No ROM needed."""
import importlib.util, os, sys, tempfile

spec = importlib.util.spec_from_file_location("soak", os.path.join(sys.argv[1], "tools", "soak.py"))
soak = importlib.util.module_from_spec(spec)
spec.loader.exec_module(soak)

with tempfile.TemporaryDirectory() as d:
    p = os.path.join(d, "h.txt")
    with open(p, "w") as f:
        f.write("0 AAAA0001 pc=00:8000 mode=1\n1 AAAA0002 pc=00:8003 mode=1\nnoise line\n")
    assert soak.read_hashes(p) == [("AAAA0001", "00:8000"), ("AAAA0002", "00:8003")]

live = [(str(i), "00:8000") for i in range(10)]
assert soak.find_stall(live, 3) is None
frozen = live[:4] + [("X", "00:9000")] * 5 + live[4:]
assert soak.find_stall(frozen, 5) == (4, ("X", "00:9000"))
assert soak.find_stall(frozen, 6) is None
# same hash but different PC is not a stall
assert soak.find_stall([("X", "00:%04X" % i) for i in range(8)], 3) is None
print("ok")
