# A fit point spline's tangent handle can be held level, upright, or parallel
# / perpendicular to a line. The handle keeps its length (the curve's
# fullness there) and the side it points to, and turns with the line.
import json
import math
import tsr

pts = [(0, 0), (2, 1.5), (4, 0.5), (6, 2)]
base = {"points": [[0, 0]] + [list(p) for p in pts] + [[0, -2], [3, -1]],
        "entities": [{"type": "spline", "fit": [1, 2, 3, 4]}, {"type": "line", "p": [5, 6]}],
        "constraints": [{"type": "fix", "p": [i + 1], "v": float(p[0]), "v2": float(p[1])} for i, p in enumerate(pts)]
        + [{"type": "fix", "p": [5], "v": 0.0, "v2": -2.0}, {"type": "fix", "p": [6], "v": 3.0, "v2": -1.0}]}
data = json.dumps(base)


def handle(d, index):
    for i, x, y, tx, ty, on in tsr.sketch_spline_handles(d, 0):
        if i == index:
            return tx, ty, on
    raise AssertionError("no handle")


def direction_at(d, index):
    """The curve's own direction at a fit point, from points on it either side."""
    x, y = json.loads(d)["points"][json.loads(d)["entities"][0]["fit"][index]][:2]
    best = None
    for k in range(-40, 41):
        for j in range(-40, 41):
            q = (x + k * 0.0005, y + j * 0.0005)
            if abs(math.hypot(q[0] - x, q[1] - y) - 0.02) < 0.0004:
                dist = tsr.sketch_curve_distance(d, 0, *q)
                if best is None or dist < best[0]:
                    best = (dist, q[0] - x, q[1] - y)
    return math.atan2(best[2], best[1])


# Level: the curve passes through the point horizontally, running the way it did.
tx0, ty0, on = handle(data, 1)
assert not on and tx0 > 0
d = tsr.sketch_constrain(data, json.dumps({"type": "handle", "p": [2], "e": [0], "v": 0}))
tx, ty, on = handle(d, 1)
assert on and abs(ty) < 1e-12 and abs(tx - 1) < 1e-12, (tx, ty)
a = direction_at(d, 1)
assert min(abs(a), abs(abs(a) - math.pi)) < 0.03, a
assert json.loads(d)["constraints"][-1]["type"] == "handle"
# The fit points did not move, and nothing else became free or fixed.
assert json.loads(d)["points"][2][:2] == [2, 1.5]
r = tsr.sketch_solve(d)
assert r["ok"] and r["dof"] == 0

# A handle with a length keeps it: only the direction is taken.
long = tsr.sketch_spline_handle(data, 0, 2, 1.2, 1.6)          # length 2, pointing up and right
d = tsr.sketch_constrain(long, json.dumps({"type": "handle", "p": [3], "e": [0], "v": 1}))
tx, ty, on = handle(d, 2)
assert on and abs(tx) < 1e-12 and abs(ty - 2) < 1e-12, (tx, ty)
# Pointing down, upright keeps it pointing down.
down = tsr.sketch_spline_handle(data, 0, 2, 0.3, -1.0)
d = tsr.sketch_constrain(down, json.dumps({"type": "handle", "p": [3], "e": [0], "v": 1}))
tx, ty, on = handle(d, 2)
assert abs(tx) < 1e-12 and ty < 0 and abs(-ty - math.hypot(0.3, 1.0)) < 1e-12, (tx, ty)

# Parallel to a line, and it follows the line when the line turns.
d = tsr.sketch_constrain(data, json.dumps({"type": "handle", "p": [2], "e": [0, 1], "v": 2}))
tx, ty, on = handle(d, 1)
n = math.hypot(3, 1)
assert on and abs(tx - 3 / n) < 1e-9 and abs(ty - 1 / n) < 1e-9, (tx, ty)
j = json.loads(d)
for c in j["constraints"]:
    if c["type"] == "fix" and c["p"] == [6]:
        c["v"], c["v2"] = 1.0, 1.0                              # the line now runs up at (1, 3)
r = tsr.sketch_solve(json.dumps(j))
assert r["ok"], r["message"]
tx, ty, on = handle(r["data"], 1)
n = math.hypot(1, 3)
assert abs(tx - 1 / n) < 1e-9 and abs(ty - 3 / n) < 1e-9, (tx, ty)
a = direction_at(r["data"], 1)
assert abs(a - math.atan2(3, 1)) < 0.03, a

# Perpendicular to it.
d = tsr.sketch_constrain(data, json.dumps({"type": "handle", "p": [3], "e": [0, 1], "v": 3}))
tx, ty, on = handle(d, 2)
assert on and abs(tx * 3 + ty * 1) < 1e-9 and abs(math.hypot(tx, ty) - 1) < 1e-9, (tx, ty)
assert tx * handle(data, 2)[0] + ty * handle(data, 2)[1] > 0          # on the side the curve ran

# One constraint per handle; the handle must be the spline's own; a line is needed.
d = tsr.sketch_constrain(data, json.dumps({"type": "handle", "p": [2], "e": [0], "v": 0}))
for bad in ({"type": "handle", "p": [2], "e": [0], "v": 1},           # already constrained
            {"type": "handle", "p": [5], "e": [0], "v": 0},           # not a point of the spline
            {"type": "handle", "p": [3], "e": [0], "v": 2},           # parallel to nothing
            {"type": "handle", "p": [3], "e": [1], "v": 0}):          # a line has no handle
    try:
        tsr.sketch_constrain(d, json.dumps(bad))
        raise AssertionError(bad)
    except RuntimeError:
        pass

# It survives a save: the constraint is in the sketch, and a body built from
# the spline is the constrained shape.
tsr.new_document()
closed = json.loads(d)
closed["points"] += [[6, -3], [0, -3]]
closed["entities"] += [{"type": "line", "p": [4, 7]}, {"type": "line", "p": [7, 8]}, {"type": "line", "p": [8, 1]}]
closed["constraints"] += [{"type": "fix", "p": [7], "v": 6.0, "v2": -3.0}, {"type": "fix", "p": [8], "v": 0.0, "v2": -3.0}]
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(closed))
assert tsr.features()[-1]["error"] == "", tsr.features()
kept = json.loads(tsr.sketch_data("Sketch1"))
assert [c for c in kept["constraints"] if c["type"] == "handle"] == [{"type": "handle", "p": [2], "e": [0]}] or \
    [c["type"] for c in kept["constraints"]].count("handle") == 1
assert kept["entities"][0]["handles"][1] == [1.0, 0.0], kept["entities"][0]["handles"]
tsr.run_command("tsr.feature.extrude", distance=1.0)
with_rule = tsr.mass_properties("Body1")["volume"]
tsr.new_document()
free = json.loads(json.dumps(closed))
free["constraints"] = [c for c in free["constraints"] if c["type"] != "handle"]
free["entities"][0].pop("handles", None)
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(free))
tsr.run_command("tsr.feature.extrude", distance=1.0)
assert abs(tsr.mass_properties("Body1")["volume"] - with_rule) > 1e-3
print("handle constraints ok")
