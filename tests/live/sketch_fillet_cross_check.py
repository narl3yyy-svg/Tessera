import json
import math
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
P, ents = sk["points"], sk["entities"]
conic = [e for e in ents if e["type"] == "spline" and e.get("kind") == "conic"]
assert len(conic) == 1 and abs(conic[0]["rho"] - 0.7) < 1e-12, conic        # rho typed while drawing
v = P[conic[0]["fit"][1]]
assert abs(v[0] - 2) < 1e-6 and abs(v[1] - 2) < 1e-6, v
arcs = [e for e in ents if e["type"] == "arc"]
assert len(arcs) == 1 and abs(arcs[0]["r"] - 0.5) < 1e-9, arcs
c = P[arcs[0]["c"]]
assert abs(c[0] - 6.5) < 1e-6 and abs(c[1] - 1.5) < 1e-6, c                 # in the quarter clicked
lines = [e for e in ents if e["type"] == "line"]
assert len(lines) == 2, lines
up = [e for e in lines if abs(P[e["p"][0]][0] - P[e["p"][1]][0]) < 1e-6][0]
level = [e for e in lines if e is not up][0]
ys = sorted(P[k][1] for k in up["p"])
xs = sorted(P[k][0] for k in level["p"])
assert abs(ys[0] - 1.5) < 1e-6 and abs(ys[1] - 3) < 1e-6, ys                # trimmed below the arc
assert abs(xs[0] - 6.5) < 1e-6 and abs(xs[1] - 9) < 1e-6, xs
print("live conic rho box and crossing fillet: OK")
