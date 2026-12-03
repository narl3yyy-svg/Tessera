# Memory check for sketch-heavy designs (not part of ctest): many sketches,
# each with a lot of geometry, each extruded. Prints resident memory as it
# builds and the time of a full rebuild.
#   STRESS_SKETCHES=80 tessera-cli --script tests/perf/stress_sketches.py
import json
import math
import os
import time

import tsr

cmd = tsr.run_command
n = int(os.environ.get("STRESS_SKETCHES", "80"))


def rss_mb():
    with open("/proc/self/status") as f:
        for line in f:
            if line.startswith("VmRSS:"):
                return int(line.split()[1]) / 1024
    return 0.0


def gear(cx, teeth=40):
    # A closed polygon of 4 points per tooth: a busy sketch.
    pts, ents = [[0, 0]], []
    for k in range(teeth * 4):
        a = 2 * math.pi * k / (teeth * 4)
        r = 1.0 if (k // 2) % 2 == 0 else 0.85
        pts.append([cx + r * math.cos(a), r * math.sin(a)])
    m = len(pts) - 1
    for k in range(m):
        ents.append({"type": "line", "p": [1 + k, 1 + (k + 1) % m]})
    return {"points": pts, "entities": ents, "constraints": []}


t0 = time.time()
start = rss_mb()
for i in range(n):
    cmd("tsr.sketch.create", plane="XY", offset=0.0, data=json.dumps(gear(i * 2.5)))
    cmd("tsr.feature.extrude", distance=0.5, operation="New Body")
    if (i + 1) % 20 == 0:
        print("%d sketches: %.0f MB (%.1f s)" % (i + 1, rss_mb(), time.time() - t0), flush=True)
first = tsr.features()[0]["id"]
t = time.time()
tsr.compute_all()
print("compute all: %.2f s, %.0f MB (started at %.0f MB)" % (time.time() - t, rss_mb(), start))
