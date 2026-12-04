# Offset's Chain Selection off: only the picked curve is copied, not the
# chain it belongs to. And an ellipse's inward offset cannot be retyped past
# the ellipse's tightest curve.
import json
import math
import tsr

# A rectangle 6 x 4: four lines sharing corners.
rect = {"points": [[0, 0], [0, 0], [6, 0], [6, 4], [0, 4]],
        "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                     {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}],
        "constraints": [{"type": "fix", "p": [i], "v": float(x), "v2": float(y)}
                        for i, (x, y) in enumerate([(0, 0), (6, 0), (6, 4), (0, 4)], start=1)]}
data = json.dumps(rect)

whole = json.loads(tsr.sketch_offset(data, 0, 0.5))
assert len(whole["entities"]) == 8                     # the chain: four more lines
one = json.loads(tsr.sketch_offset(data, 0, 0.5, chain=False))
assert len(one["entities"]) == 5                       # that line alone
new = one["entities"][4]
a, b = (one["points"][i] for i in new["p"])
assert abs(a[1] + 0.5) < 1e-9 and abs(b[1] + 0.5) < 1e-9, (a, b)          # right of (0,0) -> (6,0): below
assert sorted([round(a[0], 9), round(b[0], 9)]) == [0, 6]                    # as long as the original, not mitred
off = [c for c in one["constraints"] if c["type"] == "offset"]
assert len(off) == 1 and off[0]["e"] == [0, 4] and abs(off[0]["v"] - 0.5) < 1e-12
# The other side.
up = json.loads(tsr.sketch_offset(data, 0, -0.5, chain=False))
assert abs(up["points"][up["entities"][4]["p"][0]][1] - 0.5) < 1e-9
# The copy follows its line: retyping the distance moves it.
for c in one["constraints"]:
    if c["type"] == "offset":
        c["v"] = 1.25
r = tsr.sketch_solve(json.dumps(one))
assert r["ok"] and r["dof"] == 2, r                    # the copy's ends slide along it
moved = json.loads(r["data"])
assert abs(abs(moved["points"][moved["entities"][4]["p"][0]][1]) - 1.25) < 1e-8

# An arc of a chain, alone: concentric with its original.
slot = {"points": [[0, 0], [0, 0], [4, 0], [4, 2], [0, 2], [4, 1]],
        "entities": [{"type": "line", "p": [1, 2]}, {"type": "arc", "c": 5, "p": [2, 3], "r": 1.0},
                     {"type": "line", "p": [3, 4]}],
        "constraints": [{"type": "fix", "p": [i], "v": float(x), "v2": float(y)}
                        for i, (x, y) in enumerate([(0, 0), (4, 0), (4, 2), (0, 2), (4, 1)], start=1)]}
arc = json.loads(tsr.sketch_offset(json.dumps(slot), 1, 0.4, chain=False))
assert len(arc["entities"]) == 4 and arc["entities"][3]["type"] == "arc"
assert arc["entities"][3]["c"] == 5 and abs(abs(arc["entities"][3]["r"] - 1.0) - 0.4) < 1e-9

# A circle is its own chain either way.
circ = {"points": [[0, 0], [1, 1]], "entities": [{"type": "circle", "c": 1, "r": 2.0}], "constraints": []}
assert json.loads(tsr.sketch_offset(json.dumps(circ), 0, 0.5, chain=False))["entities"][1]["r"] == 2.5

# An ellipse 4 x 2 (half axes): its tightest curve is 2 * 2 / 4 = 1. Inward
# 0.6 is fine; retyping the dimension to 1.2 is refused and nothing moves.
ell = {"points": [[0, 0], [0, 0], [4, 0]], "entities": [{"type": "ellipse", "c": 1, "p": [2, -1], "r": 2.0}],
       "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0}, {"type": "fix", "p": [2], "v": 4.0, "v2": 0.0},
                       {"type": "radius", "e": [0], "v": 2.0}]}
inner = json.loads(tsr.sketch_offset(json.dumps(ell), 0, -0.6))
link = [c for c in inner["constraints"] if c["type"] == "offset"][0]
assert link["v2"] < 0
ok = tsr.sketch_solve(json.dumps(inner))
assert ok["ok"]
link["v"] = 1.2
r = tsr.sketch_solve(json.dumps(inner))
assert not r["ok"] and "tightest" in r["message"], r
assert json.loads(r["data"])["points"] == inner["points"]
link["v"] = 0.9
assert tsr.sketch_solve(json.dumps(inner))["ok"]
# Outward there is no limit.
outer = json.loads(tsr.sketch_offset(json.dumps(ell), 0, 0.6))
[c for c in outer["constraints"] if c["type"] == "offset"][0]["v"] = 5.0
assert tsr.sketch_solve(json.dumps(outer))["ok"]
print("offset options: OK")
