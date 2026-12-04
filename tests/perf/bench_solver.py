# Solver timing (not part of ctest): a grid of N dimensioned rectangles in one
# sketch, each tied to the next. Prints the time to create (solve) it.
#   BENCH_RECTS=100 tessera-cli --script tests/perf/bench_solver.py
import json
import os
import time

import tsr

n = int(os.environ.get("BENCH_RECTS", "100"))
pts, ents, cons = [[0, 0]], [], []
for k in range(n):
    x = k * 3.0
    base = len(pts)
    pts += [[x, 0], [x + 2.1, 0.1], [x + 1.9, 1.1], [x, 0.9]]
    e = len(ents)
    for a, b in ((0, 1), (1, 2), (2, 3), (3, 0)):
        ents.append({"type": "line", "p": [base + a, base + b]})
    cons += [{"type": "horizontal", "e": [e]}, {"type": "horizontal", "e": [e + 2]},
             {"type": "vertical", "e": [e + 1]}, {"type": "vertical", "e": [e + 3]},
             {"type": "distance", "e": [e], "v": 2.0}, {"type": "distance", "e": [e + 1], "v": 1.0}]
    if k == 0:
        cons.append({"type": "fix", "p": [base], "v": 0.0, "v2": 0.0})
    else:
        cons.append({"type": "horizontalDistance", "p": [base - 4, base], "v": 3.0})
t = time.time()
try:
    tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps({"points": pts, "entities": ents, "constraints": cons}))
    print("%d rectangles (%d lines): %.3f s" % (n, 4 * n, time.time() - t))
except Exception as ex:
    print("failed:", ex)
