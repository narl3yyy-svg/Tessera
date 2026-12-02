# Loft with rails: two square profiles 4 cm apart, the sides guided by rails
# that bulge out halfway. One rail scales each step about its middle; two
# rails stretch it between them.
import json
import tsr

cmd = tsr.run_command
square = {"points": [[0, 0], [-1, -1], [1, -1], [1, 1], [-1, 1]],
          "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                       {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}]}


def rail(side):
    # On XZ (sketch y is world Z): (side, 0) -> (2 side, 2) -> (side, 4).
    return {"points": [[0, 0], [side, 0], [2 * side, 2], [side, 4]],
            "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]}]}


cmd("tsr.sketch.create", plane="XY", data=json.dumps(square))                     # Sketch1
cmd("tsr.sketch.create", plane="XY", offset=4.0, data=json.dumps(square))         # Sketch2
cmd("tsr.sketch.create", plane="XZ", data=json.dumps(rail(1)))                    # Sketch3
cmd("tsr.sketch.create", plane="XZ", data=json.dumps(rail(-1)))                   # Sketch4

cmd("tsr.feature.loft", sections="Sketch1;Sketch2", guide="Rails", rail="Sketch3")
f = tsr.features()[-1]
assert f["error"] == "", f
lo, hi = tsr.bounding_box("Body1")
assert abs(hi[0] - 2.0) < 0.05 and abs(hi[1] - 2.0) < 0.05, (lo, hi)    # grown to 4 x 4 halfway
assert abs(lo[2]) < 1e-6 and abs(hi[2] - 4.0) < 1e-6, (lo, hi)
v = tsr.mass_properties("Body1")["volume"]
assert abs(v - 16 * 7 / 3) / (16 * 7 / 3) < 0.08, v

cmd("tsr.feature.loft", sections="Sketch1;Sketch2", guide="Rails", rail="Sketch3", rail2="Sketch4",
    operation="New Body")
lo, hi = tsr.bounding_box("Body2")
assert abs(hi[0] - 2.0) < 0.05 and abs(lo[0] + 2.0) < 0.05, (lo, hi)    # stretched in X ...
assert abs(hi[1] - 1.0) < 0.05, (lo, hi)                                  # ... not in Y
v2 = tsr.mass_properties("Body2")["volume"]
assert abs(v2 - 24) / 24 < 0.08, v2

try:
    cmd("tsr.feature.loft", sections="Sketch1;Sketch2", guide="Rails")
    raise SystemExit("a loft with no rail was accepted")
except RuntimeError as e:
    assert "Rail" in str(e), e
# A rail that stops short of the second profile is refused, not followed.
short = {"points": [[0, 0], [1, 0], [2, 1], [1.5, 2.5]],
         "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]}]}
cmd("tsr.sketch.create", plane="XZ", data=json.dumps(short))                      # Sketch5
try:
    cmd("tsr.feature.loft", sections="Sketch1;Sketch2", guide="Rails", rail="Sketch5", operation="New Body")
    raise SystemExit("a stray rail was accepted")
except RuntimeError as e:
    assert "rail must run" in str(e), e
print("loft rails: OK")
