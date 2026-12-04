import json
import math
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
P, ents = sk["points"], sk["entities"]
circles = [e for e in ents if e["type"] == "circle"]
assert len(circles) == 1 and abs(circles[0]["r"] - 1.0) < 1e-6, circles          # across 20 mm: 2-Point Circle
c = P[circles[0]["c"]]
assert abs(c[0] - 1.0) < 1e-6 and abs(c[1]) < 1e-6, c
lines = [e for e in ents if e["type"] == "line" and not e.get("construction")]
assert len(lines) == 4, lines                                                     # the 3-point rectangle
xs = sorted({round(P[k][0], 6) for e in lines for k in e["p"]})
ys = sorted({round(P[k][1], 6) for e in lines for k in e["p"]})
assert xs == [0.0, 3.0] and ys == [-4.0, -2.0], (xs, ys)
print("live palette variants: OK")
