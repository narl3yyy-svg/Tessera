# More constraints solved in space in a 3D sketch: a point on a line, a
# line's midpoint, collinear lines, the distance from a point to a line, the
# angle between lines, and Fix holding a point's height.
import json
import math
import tsr


def solve(points, entities, constraints, flat=False):
    data = {"points": [[0, 0]] + points, "entities": entities, "constraints": constraints,
            "palette": {} if flat else {"sketch3d": True}}
    r = tsr.sketch_solve(json.dumps(data))
    assert r["ok"], r["message"]
    pts = [p + [0] * (3 - len(p)) for p in json.loads(r["data"])["points"]]
    return r, pts


def fix(p, at):
    return {"type": "fix", "p": [p], "v": float(at[0]), "v2": float(at[1]), "v3": float(at[2])}


def off_line(p, a, b):
    d = [b[k] - a[k] for k in range(3)]
    v = [p[k] - a[k] for k in range(3)]
    c = [v[1] * d[2] - v[2] * d[1], v[2] * d[0] - v[0] * d[2], v[0] * d[1] - v[1] * d[0]]
    return math.hypot(*c) / math.hypot(*d)


A, B = [1, 0, 1], [3, 2, 4]                 # a line climbing through space
line = [{"type": "line", "p": [1, 2]}]
held = [fix(1, A), fix(2, B)]

# Fix holds the height: the line's ends stay where they are, fully determined.
r, p = solve([[1.2, 0.1, 0.8], [3, 2, 4.4]], line, held)
assert max(abs(p[1][k] - A[k]) for k in range(3)) < 1e-8 and max(abs(p[2][k] - B[k]) for k in range(3)) < 1e-8, p
assert r["dof"] == 0 and r["point_fixed"][1] and r["point_fixed"][2]
# An older sketch's Fix (no height) holds x and y only: the height stays free.
r, p = solve([[1, 0, 1], [3, 2, 4]], line, [{"type": "fix", "p": [1], "v": 1.0, "v2": 0.0}, fix(2, B)])
assert r["dof"] == 1 and not r["point_fixed"][1] and r["point_fixed"][2], r

# A point on the line: on it in space, with one freedom left (along the line).
r, p = solve([A, B, [2.4, 0.6, 1.0]], line, held + [{"type": "pointOnEntity", "p": [3], "e": [0]}])
assert off_line(p[3], A, B) < 1e-8, p[3]
assert r["dof"] == 1 and not r["point_fixed"][3]
# Seen from above it is on the line in a flat sketch too, but there its height is not solved.
r, q = solve([A, B, [2.4, 0.6, 1.0]], line, [fix(1, A), fix(2, B), {"type": "pointOnEntity", "p": [3], "e": [0]}], flat=True)
assert abs(q[3][2] - 1.0) < 1e-12

# The midpoint: halfway in space, fully determined.
r, p = solve([A, B, [0, 0, 0]], line, held + [{"type": "midpoint", "p": [3], "e": [0]}])
assert max(abs(p[3][k] - (A[k] + B[k]) / 2) for k in range(3)) < 1e-8, p[3]
assert r["dof"] == 0 and r["point_fixed"][3]

# Collinear: the second line lies on the first one carried on, in space.
two = line + [{"type": "line", "p": [3, 4]}]
r, p = solve([A, B, [4.2, 3.1, 5], [6, 5.3, 8.5]], two, held + [{"type": "collinear", "e": [0, 1]}])
assert off_line(p[3], A, B) < 1e-8 and off_line(p[4], A, B) < 1e-8, p
assert r["dof"] == 2                               # each end slides along the line

# Point to line distance: measured in space.
r, p = solve([A, B, [2, 3, 1]], line, held + [{"type": "distance", "p": [3], "e": [0], "v": 1.25}])
assert abs(off_line(p[3], A, B) - 1.25) < 1e-8, p[3]
assert r["dof"] == 2                               # round the line and along it

# Angle: between the directions in space.
r, p = solve([A, B, [1, 0, 1], [2.5, -1, 3]], two,
             held + [{"type": "coincident", "p": [3, 1]}, {"type": "angle", "e": [0, 1], "v": math.radians(40)},
                     {"type": "distance", "e": [1], "v": 2.0}])
d0 = [B[k] - A[k] for k in range(3)]
d1 = [p[4][k] - p[3][k] for k in range(3)]
cosine = sum(x * y for x, y in zip(d0, d1)) / (math.hypot(*d0) * math.hypot(*d1))
assert abs(math.degrees(math.acos(cosine)) - 40) < 1e-6, math.degrees(math.acos(cosine))
assert abs(math.hypot(*d1) - 2.0) < 1e-8
assert r["dof"] == 1                               # round the first line, on a cone

# Lines in the plane: the angle is the flat one, turning sense and all.
for want in (30, 135, -60, 250):
    r, p = solve([[0, 0, 0], [3, 0, 0], [0, 0, 0], [1, 0.2, 0]], two,
                 [fix(1, [0, 0, 0]), fix(2, [3, 0, 0]), fix(3, [0, 0, 0]),
                  {"type": "alongX", "e": [0]}, {"type": "distance", "e": [1], "v": 2.0},
                  {"type": "fix", "p": [4], "v": 2 * math.cos(math.radians(want)), "v2": 2 * math.sin(math.radians(want)), "v3": 0.0},
                  {"type": "angle", "e": [0, 1], "v": math.radians(want)}])
    got = math.degrees(math.atan2(p[4][1], p[4][0]))
    assert abs((got - want + 180) % 360 - 180) < 1e-6, (want, got)

# The height of a fixed point is kept through a save.
tsr.new_document()
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(
    {"points": [[0, 0], A, B], "entities": line, "constraints": held, "palette": {"sketch3d": True}}))
assert tsr.features()[-1]["error"] == "", tsr.features()
kept = json.loads(tsr.sketch_data("Sketch1"))
assert kept["constraints"][0]["v3"] == 1.0 and kept["constraints"][1]["v3"] == 4.0, kept["constraints"]
print("sketch 3d space constraints: OK")
