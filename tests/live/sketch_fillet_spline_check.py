import json
import math
import tsr
f = tsr.features()[0]
data = f["inputs"]["data"]
sk = json.loads(data)
P, ents = sk["points"], sk["entities"]
arcs = [i for i, e in enumerate(ents) if e["type"] == "arc"]
splines = [i for i, e in enumerate(ents) if e["type"] == "spline"]
assert len(arcs) == 1 and len(splines) == 1, ents
arc = ents[arcs[0]]
c = P[arc["c"]]
assert abs(arc["r"] - 0.5) < 1e-9, arc
for k in arc["p"]:
    assert abs(math.hypot(P[k][0] - c[0], P[k][1] - c[1]) - 0.5) < 1e-7
assert abs(c[1] - 0.5) < 1e-7, c                                  # tangent to the line y = 0
tangents = [k for k in sk["constraints"] if k["type"] == "tangent" and arcs[0] in k["e"]]
assert len(tangents) == 2, sk["constraints"]
# The spline leaves the arc in the arc's direction.
sp = ents[splines[0]]
x, y, dx, dy, _ = tsr.sketch_curve_end(data, splines[0], False)
assert sp["fit"][0] in arc["p"], (sp, arc)
end = arc["p"].index(sp["fit"][0])
ax, ay, adx, ady, _ = tsr.sketch_curve_end(data, arcs[0], end == 1)
assert abs(dx * ady - dy * adx) < 1e-6, ((dx, dy), (adx, ady))
assert abs(P[sp["fit"][-1]][0] - 5) < 1e-6 and abs(P[sp["fit"][-1]][1] - 3) < 1e-6, P[sp["fit"][-1]]
print("live sketch fillet on a spline: OK")
