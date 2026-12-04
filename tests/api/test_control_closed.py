# A control point spline can be closed (its frame's last point is its first):
# a periodic B-spline round the frame, cubic (quadratic on a three point
# frame), smooth everywhere and a profile like any closed curve.
import json
import tsr


def area_of(frame, degree):
    """The closed uniform B-spline's area, from points along each span."""
    n = len(frame)
    pts = []
    for i in range(n):
        q = [frame[(i + k) % n] for k in range(degree + 1)]
        for j in range(4000):
            t = j / 4000
            if degree == 3:
                w = ((1 - t) ** 3 / 6, (3 * t ** 3 - 6 * t ** 2 + 4) / 6, (-3 * t ** 3 + 3 * t ** 2 + 3 * t + 1) / 6, t ** 3 / 6)
            else:
                w = ((1 - t) ** 2 / 2, (-2 * t ** 2 + 2 * t + 1) / 2, t ** 2 / 2)
            pts.append((sum(a * p[0] for a, p in zip(w, q)), sum(a * p[1] for a, p in zip(w, q))))
    return abs(0.5 * sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])))


def sketch_of(frame):
    k = list(range(1, len(frame) + 1))
    return {"points": [[0, 0]] + [list(p) for p in frame],
            "entities": [{"type": "spline", "kind": "control", "fit": k + [1]}],
            "constraints": [{"type": "fix", "p": [i], "v": float(p[0]), "v2": float(p[1])} for i, p in zip(k, frame)]}


for frame, degree in ((((0, 0), (4, 0), (4, 4), (0, 4)), 3),
                      (((0, 0), (5, 0), (6, 3), (3, 5), (-1, 3)), 3),
                      (((0, 0), (4, 0), (2, 3)), 2)):
    tsr.new_document()
    tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(sketch_of(frame)))
    assert tsr.features()[-1]["error"] == "", tsr.features()
    tsr.run_command("tsr.feature.extrude", distance=1.0)
    v = tsr.mass_properties("Body1")["volume"]
    a = area_of(frame, degree)
    assert abs(v - a) < 1e-6 * a, (frame, v, a)
    assert a < 0.9 * 16 or len(frame) != 4          # well inside its frame
    if len(frame) == 4:                              # the square's curve is centred on it
        c = tsr.mass_properties("Body1")["center"]
        assert max(abs(c[0] - 2), abs(c[1] - 2), abs(c[2] - 0.5)) < 1e-7, c

# Round the square frame the curve is as far from each corner as from the
# next (the same shape four times), and it stays inside the frame.
sq = json.dumps(sketch_of(((0, 0), (4, 0), (4, 4), (0, 4))))
d = [tsr.sketch_curve_distance(sq, 0, x, y) for x, y in ((0, 0), (4, 0), (4, 4), (0, 4))]
assert max(d) - min(d) < 1e-9 and d[0] > 0.5, d
assert tsr.sketch_curve_distance(sq, 0, 2, 2) > 1.2

# A line across it cuts it in two places: Trim takes the part clicked.
cut = json.loads(sq)
cut["points"] += [[-1, 2], [5, 2]]
cut["entities"].append({"type": "line", "p": [5, 6]})
cut["constraints"] += [{"type": "fix", "p": [5], "v": -1.0, "v2": 2.0}, {"type": "fix", "p": [6], "v": 5.0, "v2": 2.0}]
assert len(tsr.sketch_crossings(json.dumps(cut), 0)) == 2
out = json.loads(tsr.sketch_trim(json.dumps(cut), 0, 2, 3.4))       # the top goes
spl = [e for e in out["entities"] if e["type"] == "spline"]
assert len(spl) == 1 and spl[0]["fit"][0] != spl[0]["fit"][-1], out["entities"]
assert all(out["points"][k][1] <= 2 + 1e-7 for k in spl[0]["fit"]), [out["points"][k] for k in spl[0]["fit"]]
# The piece and the line close a profile: the lower half of the shape.
tsr.new_document()
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(out))
assert tsr.features()[-1]["error"] == "", tsr.features()
tsr.run_command("tsr.feature.extrude", distance=1.0)
half = tsr.mass_properties("Body1")["volume"]
whole = area_of(((0, 0), (4, 0), (4, 4), (0, 4)), 3)
assert abs(half - whole / 2) < 1e-4 * whole, (half, whole)
print("closed control point splines: OK")
