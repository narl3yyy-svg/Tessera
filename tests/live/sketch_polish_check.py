import json
import math
import tsr
sk = json.loads(tsr.sketch_data("Sketch1"))
pts = sk["points"]
dims = [c for c in sk["constraints"] if c.get("name") == "d1"]
assert len(dims) == 1, sk["constraints"]
line = sk["entities"][0]
a, b = pts[line["p"][0]], pts[line["p"][1]]
assert abs(math.hypot(b[0] - a[0], b[1] - a[1]) - 4.0) < 1e-6, (a, b)     # aligned: its true length
mids = [c for c in sk["constraints"] if c["type"] == "midpoint"]
assert len(mids) == 1, sk["constraints"]
circle = [e for e in sk["entities"] if e["type"] == "circle"][0]
c = pts[circle["c"]]
assert abs(c[0] + 4.0) < 1e-6 and abs(c[1] + 4.0) < 1e-6, c
print("live sketch polish: OK")
