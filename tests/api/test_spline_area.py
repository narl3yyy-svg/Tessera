# The surface area of a solid with spline edges: an extruded closed spline's
# area is twice its profile plus its outline times the height. (The standard
# integration was up to 0.07% off on the swept sides.)
import json
import math
import tsr


def outline(frame):
    """Points along the closed uniform cubic B-spline round a frame."""
    n = len(frame)
    pts = []
    for i in range(n):
        q = [frame[(i + k) % n] for k in range(4)]
        for j in range(4000):
            t = j / 4000
            w = ((1 - t) ** 3 / 6, (3 * t ** 3 - 6 * t ** 2 + 4) / 6, (-3 * t ** 3 + 3 * t ** 2 + 3 * t + 1) / 6, t ** 3 / 6)
            pts.append((sum(a * p[0] for a, p in zip(w, q)), sum(a * p[1] for a, p in zip(w, q))))
    return pts


for frame in (((0, 0), (4, 0), (4, 4), (0, 4)),
              ((0, 0), (5, 0), (6, 3), (3, 5), (-1, 3)),
              ((0, 0), (9, 0), (9.5, 1), (1, 1.2), (0.5, 6), (-1, 3))):
    pts = outline(frame)
    area = abs(0.5 * sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])))
    around = sum(math.dist(p, q) for p, q in zip(pts, pts[1:] + pts[:1]))
    k = list(range(1, len(frame) + 1))
    tsr.new_document()
    tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(
        {"points": [[0, 0]] + [list(p) for p in frame],
         "entities": [{"type": "spline", "kind": "control", "fit": k + [1]}], "constraints": []}))
    tsr.run_command("tsr.feature.extrude", distance=2.0)
    m = tsr.mass_properties("Body1")
    want = 2 * area + 2 * around
    assert abs(m["area"] - want) < 5e-5 * want, (frame, m["area"], want)
    assert abs(m["volume"] - 2 * area) < 1e-6 * area

# A surface body: the spline swept up, its sides alone.
frame = ((0, 0), (9, 0), (9.5, 1), (1, 1.2), (0.5, 6), (-1, 3))
pts = outline(frame)
around = sum(math.dist(p, q) for p, q in zip(pts, pts[1:] + pts[:1]))
tsr.new_document()
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(
    {"points": [[0, 0]] + [list(p) for p in frame],
     "entities": [{"type": "spline", "kind": "control", "fit": [1, 2, 3, 4, 5, 6, 1]}], "constraints": []}))
tsr.run_command("tsr.surface.extrude", distance=2.0)
m = tsr.mass_properties("Body1")
assert m["volume"] == 0 and abs(m["area"] - 2 * around) < 5e-5 * 2 * around, (m, 2 * around)

# A plain box and a cylinder are as before.
tsr.new_document()
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(
    {"points": [[0, 0], [0, 0], [3, 0], [3, 2], [0, 2], [10, 0]],
     "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 4]},
                  {"type": "line", "p": [4, 1]}, {"type": "circle", "c": 5, "r": 1.5}], "constraints": []}))
tsr.run_command("tsr.feature.extrude", distance=4.0)
areas = sorted(tsr.mass_properties(b)["area"] for b in ("Body1", "Body2"))
assert abs(areas[0] - 52.0) < 1e-9 or abs(areas[1] - 52.0) < 1e-9, areas
round_one = 2 * math.pi * 1.5 ** 2 + 2 * math.pi * 1.5 * 4
assert min(abs(a - round_one) for a in areas) < 1e-9, areas
print("spline area: OK")
