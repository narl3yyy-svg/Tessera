# Offset of a spline or an ellipse keeps its link: one Offset dimension holds
# the copy the distance from the original; a new distance or a moved
# original rebuilds the copy.
import json
import math
import tsr

cmd = tsr.run_command


def ellipse_gap(data, copy):
    # How far the copy's fit points are from the ellipse x^2/9 + y^2/4 = 1 (sampled).
    sk = json.loads(data)
    P = sk["points"]
    out = []
    for k in sk["entities"][copy]["fit"][:-1]:
        x, y = P[k]
        out.append(min(math.hypot(x - 3 * math.cos(t), y - 2 * math.sin(t))
                       for t in (2 * math.pi * i / 20000 for i in range(20000))))
    return out


el = {"points": [[0, 0], [0, 0], [3, 0]],
      "entities": [{"type": "ellipse", "c": 1, "p": [2, -1], "r": 2.0}],
      "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0}, {"type": "fix", "p": [2], "v": 3.0, "v2": 0.0},
                      {"type": "radius", "e": [0], "v": 2.0}]}
data = tsr.sketch_offset(json.dumps(el), 0, 0.5)
sk = json.loads(data)
links = [k for k in sk["constraints"] if k["type"] == "offset"]
assert len(links) == 1 and links[0]["e"] == [0, 1] and abs(links[0]["v"] - 0.5) < 1e-12, sk["constraints"]
assert all(abs(g - 0.5) < 1e-4 for g in ellipse_gap(data, 1)), ellipse_gap(data, 1)

# The distance retyped: the sketch replays and the copy is rebuilt 8 mm out.
for k in sk["constraints"]:
    if k["type"] == "offset":
        k["v"] = 0.8
        k["name"] = "d1"
cmd("tsr.sketch.create", plane="XY", data=json.dumps(sk))
name = tsr.features()[-1]["name"]
again = tsr.sketch_data(name)
assert all(abs(g - 0.8) < 1e-4 for g in ellipse_gap(again, 1)), ellipse_gap(again, 1)
# From the parameters table too.
tsr.set_sketch_dimension("d1", "3 mm")
again = tsr.sketch_data(name)
assert all(abs(g - 0.3) < 1e-4 for g in ellipse_gap(again, 1)), ellipse_gap(again, 1)
# Extruded (both profiles): everything inside the copy, a little more than
# an ellipse 3 mm bigger each way (an offset of an ellipse is rounder).
cmd("tsr.feature.extrude", distance=1.0)
v = tsr.mass_properties("Body1")["volume"]
assert math.pi * 3.3 * 2.3 < v < math.pi * 3.3 * 2.3 * 1.01, v

# A spline: its copy follows when a fit point of the original moves.
sp = {"points": [[0, 0], [0, 0], [2, 1], [4, 0]],
      "entities": [{"type": "spline", "fit": [1, 2, 3]}],
      "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0}, {"type": "fix", "p": [3], "v": 4.0, "v2": 0.0},
                      {"type": "fix", "p": [2], "v": 2.0, "v2": 1.0}]}
data = tsr.sketch_offset(json.dumps(sp), 0, 0.4)
sk = json.loads(data)
copy = sk["entities"][1]
side = [k for k in sk["constraints"] if k["type"] == "offset"][0]
first = sk["points"][copy["fit"][0]]
assert abs(math.hypot(first[0], first[1]) - 0.4) < 1e-9, first       # 4 mm from the start, square to it
for k in sk["constraints"]:
    if k["type"] == "fix" and k["p"] == [2]:
        k["v2"] = 2.0                                                # the middle fit point raised
cmd("tsr.sketch.create", plane="XZ", data=json.dumps(sk))
moved = json.loads(tsr.sketch_data(tsr.features()[-1]["name"]))
mfirst = moved["points"][moved["entities"][1]["fit"][0]]
assert abs(math.hypot(mfirst[0], mfirst[1]) - 0.4) < 1e-9 and math.hypot(mfirst[0] - first[0], mfirst[1] - first[1]) > 0.01
x, y, dx, dy, _ = tsr.sketch_curve_end(json.dumps(moved), 0, False)
assert abs(mfirst[0] * dx + mfirst[1] * dy) < 1e-9                   # still square to the original's start
print("offset curves stay linked: OK")
