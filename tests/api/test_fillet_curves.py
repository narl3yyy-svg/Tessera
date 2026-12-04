# Sketch Fillet where splines and elliptical arcs meet other curves: the
# curves are cut back to where an arc of the radius touches them and the arc
# stays tangent to both (a spline is built to leave the arc in its direction;
# an elliptical arc's normal there passes through the arc's centre).
import json
import math
import tsr


def dist(p, q):
    return math.hypot(p[0] - q[0], p[1] - q[1])


def of_type(out, t):
    return [i for i, e in enumerate(out["entities"]) if e["type"] == t]


def check_arc(data, r):
    # The new arc: its radius, and each end shared with a curve running on in
    # the arc's own direction there.
    out = json.loads(data)
    P, ents = out["points"], out["entities"]
    arc = of_type(out, "arc")[-1]
    a = ents[arc]
    c = P[a["c"]]
    for k in a["p"]:
        assert abs(dist(P[k], c) - r) < 1e-7, (P[k], c)
    tangents = [k["e"] for k in out["constraints"] if k["type"] == "tangent" and arc in k["e"]]
    assert len(tangents) == 2, out["constraints"]
    for pair in tangents:
        other = pair[0] if pair[1] == arc else pair[1]
        for at_end in (False, True):
            x, y, dx, dy, _ = tsr.sketch_curve_end(data, other, at_end)
            for k, arc_end in ((a["p"][0], False), (a["p"][1], True)):
                if dist([x, y], P[k]) < 1e-7:
                    ax, ay, adx, ady, _ = tsr.sketch_curve_end(data, arc, arc_end)
                    assert abs(dx * ady - dy * adx) < 1e-6, ((dx, dy), (adx, ady))   # one direction
    return out, arc


# A line meeting a fit point spline at (4, 0).
sk = {"points": [[0, 0], [0, 0], [4, 0], [5, 1], [5, 3]],
      "entities": [{"type": "line", "p": [1, 2]}, {"type": "spline", "fit": [2, 3, 4]}], "constraints": []}
data = tsr.sketch_fillet(json.dumps(sk), 0, 1, 0.3)
out, arc = check_arc(data, 0.3)
P = out["points"]
spl = out["entities"][of_type(out, "spline")[0]]
assert P[spl["fit"][-1]] == [5, 3] and [5, 1] in [P[k] for k in spl["fit"]], spl   # the far part kept
line = out["entities"][0]
assert abs(max(P[line["p"][0]][0], P[line["p"][1]][0]) - 4) > 0.05, line           # the line cut back
assert abs(P[out["entities"][arc]["c"]][1] - 0.3) < 1e-7                            # tangent to the line
# The far end of the line moves: the solve keeps the arc on the line and the
# spline leaving the arc smoothly.
moved = json.loads(data)
moved["constraints"].append({"type": "fix", "p": [1], "v": 0.0, "v2": -0.5})
for k in (2, 3):
    moved["constraints"].append({"type": "fix", "p": [k], "v": P[k][0], "v2": P[k][1]})
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(moved))
solved = tsr.sketch_data(tsr.features()[-1]["name"])
m, marc = check_arc(solved, 0.3)
mP = m["points"]
assert abs(mP[1][1] + 0.5) < 1e-9 and dist(mP[m["entities"][marc]["c"]], P[out["entities"][arc]["c"]]) > 1e-3
tsr.undo()

# A closed quarter ellipse (semi-axes 3 and 2): the corner at (3, 0) between
# the bottom line and the elliptical arc rounded. Extruded, its area is the
# boundary traced through the touch points.
qe = {"points": [[0, 0], [0, 0], [3, 0], [3, 0], [0, 2]],
      "entities": [{"type": "ellipse", "c": 1, "p": [2, -1], "r": 2.0, "ends": [3, 4]},
                   {"type": "line", "p": [4, 1]}, {"type": "line", "p": [1, 3]}],
      "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0}, {"type": "fix", "p": [2], "v": 3.0, "v2": 0.0}]}
r = 0.4
data = tsr.sketch_fillet(json.dumps(qe), 2, 0, r)
out, arc = check_arc(data, r)
P, ents = out["points"], out["entities"]
a = ents[arc]
c = P[a["c"]]
ell = ents[of_type(out, "ellipse")[0]]
t_line = next(P[k] for k in a["p"] if abs(P[k][1]) < 1e-9)
t_ell = next(P[k] for k in a["p"] if abs(P[k][1]) > 1e-9)
assert abs((t_ell[0] / 3) ** 2 + (t_ell[1] / 2) ** 2 - 1) < 1e-9, t_ell             # on the ellipse
n = (t_ell[0] / 9, t_ell[1] / 4)
assert abs(n[0] * (c[1] - t_ell[1]) - n[1] * (c[0] - t_ell[0])) < 1e-9               # centre on its normal
assert abs(c[1] - r) < 1e-9 and dist(c, [0, 0]) < 3, c                               # inside, above the line
assert ell["ends"][0] in a["p"] and P[ell["ends"][1]] == [0, 2], ell                 # the arc starts at the touch
# The boundary: (0,0) -> t_line, the arc to t_ell, the ellipse up to (0, 2), back down.
poly = [[0, 0], t_line]
a0 = math.atan2(t_line[1] - c[1], t_line[0] - c[0])
a1 = math.atan2(t_ell[1] - c[1], t_ell[0] - c[0])
a1 += 2 * math.pi * (a1 < a0)
poly += [[c[0] + r * math.cos(a0 + (a1 - a0) * k / 400), c[1] + r * math.sin(a0 + (a1 - a0) * k / 400)] for k in range(1, 400)]
e0 = math.atan2(t_ell[1] / 2, t_ell[0] / 3)
poly += [[3 * math.cos(e0 + (math.pi / 2 - e0) * k / 2000), 2 * math.sin(e0 + (math.pi / 2 - e0) * k / 2000)] for k in range(2001)]
area = 0.5 * sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(poly, poly[1:] + poly[:1]))
tsr.run_command("tsr.sketch.create", plane="XY", data=data)
tsr.run_command("tsr.feature.extrude", distance=1.0)
v = tsr.mass_properties("Body1")["volume"]
assert abs(v - area) < 2e-6, (v, area)
assert area < math.pi * 6 / 4, area                                                  # a little smaller than the quarter

# A conic meeting a line: the conic piece left is a fit point spline.
cn = {"points": [[0, 0], [0, 0], [2, 0], [2, 2], [4, 2]],
      "entities": [{"type": "spline", "kind": "conic", "fit": [1, 2, 4], "rho": 0.5},
                   {"type": "line", "p": [4, 3]}], "constraints": []}
data = tsr.sketch_fillet(json.dumps(cn), 0, 1, 0.25)
out, arc = check_arc(data, 0.25)

# Two lines that cross (an X at (2, 2)): the sides picked stay, the rest of
# each line is trimmed off at the arc.
xs = {"points": [[0, 0], [0, 2], [5, 2], [2, 0], [2, 5]],
      "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [3, 4]}], "constraints": []}
data = tsr.sketch_fillet(json.dumps(xs), 0, 1, 0.5, pick_a=(4, 2), pick_b=(2, 4))
out, arc = check_arc(data, 0.5)
P, ents = out["points"], out["entities"]
assert dist(P[ents[arc]["c"]], [2.5, 2.5]) < 1e-7, P[ents[arc]["c"]]
h = sorted(P[k][0] for k in ents[0]["p"])
v = sorted(P[k][1] for k in ents[1]["p"])
assert abs(h[0] - 2.5) < 1e-7 and abs(h[1] - 5) < 1e-7 and abs(v[0] - 2.5) < 1e-7 and abs(v[1] - 5) < 1e-7, (h, v)
# The other sides picked: the arc sits in the opposite quarter.
data = tsr.sketch_fillet(json.dumps(xs), 0, 1, 0.5, pick_a=(0.5, 2), pick_b=(2, 0.5))
out, arc = check_arc(data, 0.5)
assert dist(out["points"][out["entities"][arc]["c"]], [1.5, 1.5]) < 1e-7

# Two lines that stop short of their corner at (4, 0): both are extended to the arc.
gap = {"points": [[0, 0], [0, 0], [3, 0], [4, 1], [4, 4]],
       "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [3, 4]}], "constraints": []}
data = tsr.sketch_fillet(json.dumps(gap), 0, 1, 0.4)
out, arc = check_arc(data, 0.4)
P, ents = out["points"], out["entities"]
assert dist(P[ents[arc]["c"]], [3.6, 0.4]) < 1e-7, P[ents[arc]["c"]]
assert abs(max(P[k][0] for k in ents[0]["p"]) - 3.6) < 1e-7 and abs(min(P[k][1] for k in ents[1]["p"]) - 0.4) < 1e-7
# Parallel lines never meet.
par = {"points": [[0, 0], [0, 0], [3, 0], [0, 1], [3, 1]],
       "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [3, 4]}], "constraints": []}
try:
    tsr.sketch_fillet(json.dumps(par), 0, 1, 0.2)
    raise AssertionError("parallel lines were filleted")
except RuntimeError as e:
    assert "do not meet" in str(e), e

# A line crossing a spline: the spline's picked side stays, cut at the arc.
ls = {"points": [[0, 0], [0, 1], [6, 1], [1, -1], [3, 2], [5, 5]],
      "entities": [{"type": "line", "p": [1, 2]}, {"type": "spline", "fit": [3, 4, 5]}], "constraints": []}
data = tsr.sketch_fillet(json.dumps(ls), 0, 1, 0.3, pick_a=(5.5, 1), pick_b=(4.5, 4.2))
out, arc = check_arc(data, 0.3)
P, ents = out["points"], out["entities"]
spl = ents[of_type(out, "spline")[0]]
assert P[spl["fit"][-1]] == [5, 5] and min(P[k][1] for k in spl["fit"]) > 1, spl     # only the part above the line
assert abs(P[ents[arc]["c"]][1] - 1.3) < 1e-7, P[ents[arc]["c"]]

# Refused: a radius too large, a closed curve, curves that do not meet.
for bad, msg in ((lambda: tsr.sketch_fillet(json.dumps(sk), 0, 1, 50.0), "does not fit"),
                 (lambda: tsr.sketch_fillet(json.dumps({"points": [[0, 0], [0, 0], [2, 0], [5, 0]],
                                                        "entities": [{"type": "ellipse", "c": 1, "p": [2, -1], "r": 1.0},
                                                                     {"type": "line", "p": [2, 3]}]}), 0, 1, 0.2),
                  "closed"),
                 (lambda: tsr.sketch_fillet(json.dumps({"points": [[0, 0], [0, -5], [1, -5], [3, 0], [4, 1], [5, 3]],
                                                        "entities": [{"type": "line", "p": [1, 2]},
                                                                     {"type": "spline", "fit": [3, 4, 5]}]}), 0, 1, 0.2),
                  "do not meet or cross")):
    try:
        bad()
        raise AssertionError("accepted: " + msg)
    except RuntimeError as e:
        assert msg in str(e), e
print("sketch fillet on splines and ellipses: OK")
