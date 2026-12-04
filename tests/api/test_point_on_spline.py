# A point can be kept on a spline itself (not only on its fit points): the
# solver holds it on the curve as the curve changes, Extend ties a line's new
# end to the spline it reaches, and Trim ties the ends it makes to the curves
# they were cut at.
import json
import tsr


def solved(sk):
    tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(sk))
    f = tsr.features()[-1]
    assert f["error"] == "", f
    out = tsr.sketch_data(f["name"])
    tsr.undo()
    return out


def fix(k, x, y):
    return {"type": "fix", "p": [k], "v": float(x), "v2": float(y)}


def on(data, entity, point, tol=1e-7):
    p = json.loads(data)["points"][point]
    d = tsr.sketch_curve_distance(data, entity, p[0], p[1])
    assert d < tol, (entity, p, d)


# A spline through three fixed points and a vertical line whose lower end is
# kept on it: the end drops onto the curve.
sk = {"points": [[0, 0], [0, 0], [2, 1], [4, 0], [1, 3], [1, 1.5]],
      "entities": [{"type": "spline", "fit": [1, 2, 3]}, {"type": "line", "p": [4, 5]}],
      "constraints": [fix(1, 0, 0), fix(2, 2, 1), fix(3, 4, 0), fix(4, 1, 3), {"type": "vertical", "e": [1]},
                      {"type": "pointOnEntity", "p": [5], "e": [0]}]}
out = solved(sk)
P = json.loads(out)["points"]
assert abs(P[5][0] - 1) < 1e-9 and 0.3 < P[5][1] < 1.2, P[5]
on(out, 0, 5)
y_before = P[5][1]
# The spline's middle point lifted: the line's end follows the curve up.
sk["constraints"][1] = fix(2, 2, 2)
out = solved(sk)
P = json.loads(out)["points"]
assert abs(P[5][0] - 1) < 1e-9 and P[5][1] > y_before + 0.3, (P[5], y_before)
on(out, 0, 5)
# Past the spline's end the point rides the curve carried on straight: a
# point held at x = 5 still solves.
far = json.loads(json.dumps(sk))
far["points"][4] = [5, 3]
far["points"][5] = [5, 1]
far["constraints"][3] = fix(4, 5, 3)
out = solved(far)
assert abs(json.loads(out)["points"][5][0] - 5) < 1e-9

# A point on a control point spline and on a conic.
for curve in ({"type": "spline", "kind": "control", "fit": [1, 2, 3]},
              {"type": "spline", "kind": "conic", "fit": [1, 2, 3], "rho": 0.5}):
    c = json.loads(json.dumps(sk))
    c["entities"][0] = curve
    out = solved(c)
    on(out, 0, 5)
    assert abs(json.loads(out)["points"][5][0] - 1) < 1e-9

# Extend: a line that stops short of a spline reaches it and stays on it.
ex = {"points": [[0, 0], [0, 2], [2, 3], [4, 2], [1, 0], [1, 1]],
      "entities": [{"type": "spline", "fit": [1, 2, 3]}, {"type": "line", "p": [4, 5]}],
      "constraints": [fix(1, 0, 2), fix(2, 2, 3), fix(3, 4, 2), fix(4, 1, 0)]}
data = tsr.sketch_extend(json.dumps(ex), 1, 1, 1)
e = json.loads(data)
ties = [k for k in e["constraints"] if k["type"] == "pointOnEntity"]
assert len(ties) == 1 and ties[0]["e"] == [0] and ties[0]["p"] == [5], e["constraints"]
on(data, 0, 5)
# The spline pulled down: the line's end comes with it (still straight up from its start).
e["constraints"][1] = fix(2, 2, 2.2)
e["constraints"].append({"type": "vertical", "e": [1]})
out = solved(e)
P = json.loads(out)["points"]
on(out, 0, 5)
assert abs(P[5][0] - 1) < 1e-9 and P[5][1] < json.loads(data)["points"][5][1] - 0.2, P[5]

# Trim: a spline crossed by a line, its far part trimmed away. The new end is
# on the line and stays there when the line moves.
tr = {"points": [[0, 0], [0, 0], [2, 1], [4, 0], [6, 1], [3, -2], [3, 3]],
      "entities": [{"type": "spline", "fit": [1, 2, 3, 4]}, {"type": "line", "p": [5, 6]}],
      "constraints": [fix(1, 0, 0), fix(2, 2, 1), fix(5, 3, -2), fix(6, 3, 3)]}
data = tsr.sketch_trim(json.dumps(tr), 0, 5, 0.4)
t = json.loads(data)
spl = [i for i, x in enumerate(t["entities"]) if x["type"] == "spline"]
line = [i for i, x in enumerate(t["entities"]) if x["type"] == "line"][0]
assert len(spl) == 1, t["entities"]
ties = [k for k in t["constraints"] if k["type"] == "pointOnEntity"]
assert len(ties) == 1 and ties[0]["e"] == [line], t["constraints"]
end = ties[0]["p"][0]
assert end == t["entities"][spl[0]]["fit"][-1] and abs(t["points"][end][0] - 3) < 1e-7, (end, t["points"][end])
# The line moved to x = 3.5: the spline's end slides along with it.
lp = t["entities"][line]["p"]
for k in t["constraints"]:
    if k["type"] == "fix" and k["p"][0] in lp:
        k["v"] = 3.5
out = solved(t)
P = json.loads(out)["points"]
assert abs(P[end][0] - 3.5) < 1e-7, P[end]

# Trim: a spline cut by another spline is tied to that curve.
two = {"points": [[0, 0], [0, 0], [2, 1], [4, 0], [6, 1], [3, -2], [3.4, 0.5], [3, 3]],
       "entities": [{"type": "spline", "fit": [1, 2, 3, 4]}, {"type": "spline", "fit": [5, 6, 7]}],
       "constraints": []}
data = tsr.sketch_trim(json.dumps(two), 0, 5.5, 0.8)
t = json.loads(data)
ties = [k for k in t["constraints"] if k["type"] == "pointOnEntity"]
assert len(ties) == 1, t["constraints"]
on(data, ties[0]["e"][0], ties[0]["p"][0])
cutter = t["entities"][ties[0]["e"][0]]
assert len(cutter["fit"]) == 3 and "handles" not in cutter, t["entities"]   # the crossing spline, not the piece
out = solved(t)
on(out, ties[0]["e"][0], ties[0]["p"][0])

# Trim: an ellipse cut by two lines; the arc left has both ends on the lines.
el = {"points": [[0, 0], [0, 0], [3, 0], [-4, 1], [4, 1], [-4, -1], [4, -1]],
      "entities": [{"type": "ellipse", "c": 1, "p": [2, -1], "r": 2.0},
                   {"type": "line", "p": [3, 4]}, {"type": "line", "p": [5, 6]}],
      "constraints": [fix(1, 0, 0), fix(2, 3, 0)] + [fix(k, x, y) for k, x, y in ((3, -4, 1), (4, 4, 1), (5, -4, -1), (6, 4, -1))]}
data = tsr.sketch_trim(json.dumps(el), 0, 3, 0)          # the right-hand cap goes
t = json.loads(data)
ties = [k for k in t["constraints"] if k["type"] == "pointOnEntity" and t["entities"][k["e"][0]]["type"] == "line"]
assert len(ties) == 2 and sorted(k["e"][0] for k in ties) == [0, 1], t["constraints"]
out = solved(t)
for k in ties:
    on(out, k["e"][0], k["p"][0])
print("point on spline, tied Trim and Extend ends: OK")
