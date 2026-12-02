# Constraints in a 3D sketch, as in the familiar tool: heights are solved too,
# lengths are in space, and lines can be held along the X, Y or Z axis.
import json
import math
import tsr

data = {
    "points": [[0, 0], [0.1, 0.2, 0.3], [1, 0.3, 0.7], [1, 1, 2], [0.5, -1, 0.4]],
    "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]}, {"type": "line", "p": [2, 4]}],
    "constraints": [
        {"type": "coincident", "p": [0, 1]},              # starts at the origin
        {"type": "alongX", "e": [0]},
        {"type": "distance", "e": [0], "v": 2.0},          # 20 mm along X
        {"type": "alongZ", "e": [1]},
        {"type": "distance", "e": [1], "v": 1.5},          # then 15 mm straight up
        {"type": "perpendicular", "e": [0, 2]},            # a third line square to the first, in space
        {"type": "distance", "e": [2], "v": 1.0},
    ],
    "palette": {"sketch3d": True},
}
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(data))
f = tsr.features()[-1]
assert f["error"] == "", f
s = json.loads(tsr.sketch_data("Sketch1"))
pts = [p + [0] * (3 - len(p)) for p in s["points"]]
near = lambda a, b: all(abs(x - y) < 1e-6 for x, y in zip(a, b))
assert near(pts[1], [0, 0, 0]), pts[1]
assert near(pts[2], [2, 0, 0]), pts[2]                      # along X, 2 cm, in space
assert near(pts[3], [2, 0, 1.5]), pts[3]                    # straight up 1.5 cm (height solved)
d = [pts[4][k] - pts[2][k] for k in range(3)]
assert abs(math.hypot(*d) - 1.0) < 1e-6 and abs(d[0]) < 1e-6, (pts[4], d)   # square to the X line

# The same constraints in a flat sketch: heights are not unknowns, Along Z is refused.
flat = dict(data)
flat["palette"] = {}
try:
    tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(flat))
    assert tsr.features()[-1]["error"] != "", "Along Z accepted in a flat sketch"
except RuntimeError:
    pass
print("sketch 3d constraints: OK")
