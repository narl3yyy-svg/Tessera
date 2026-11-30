# Loft with a centre line: the profiles carried along a path drawn in another sketch.
import json
import tsr

cmd = tsr.run_command


def square(half, offset):
    cmd("tsr.sketch.create", plane="XY", offset=offset, data=json.dumps({
        "points": [[0, 0], [-half, -half], [half, -half], [half, half], [-half, half]],
        "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                     {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}],
        "constraints": []}))


square(0.5, 0.0)
square(0.5, 4.0)
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [0, 4]], "entities": [{"type": "line", "p": [0, 1]}], "constraints": []}))
cmd("tsr.feature.loft", sections="Sketch1;Sketch2", guide="Centerline", centerline="Sketch3")
v = tsr.mass_properties("Body1")["volume"]
assert abs(v - 4.0) < 1e-3, v
lo, hi = tsr.bounding_box("Body1")
assert abs(lo[2]) < 1e-6 and abs(hi[2] - 4) < 1e-6, (lo, hi)

# A bigger top: it blends from 10 to 20 mm square along the line (straight sides).
tsr.new_document()
square(0.5, 0.0)
square(1.0, 4.0)
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [0, 4]], "entities": [{"type": "line", "p": [0, 1]}], "constraints": []}))
# Sections left empty: every sketch but the centre line.
cmd("tsr.feature.loft", guide="Centerline", centerline="Sketch3")
v = tsr.mass_properties("Body1")["volume"]
frustum = 4 / 3 * (1 + 4 + 2)
assert abs(v - frustum) < 0.02 * frustum, (v, frustum)
assert tsr.features()[-1]["inputs"]["sections"] == "Sketch1;Sketch2"
# The centre line must not be a profile.
try:
    cmd("tsr.feature.loft", sections="Sketch1;Sketch3", guide="Centerline", centerline="Sketch3")
    raise AssertionError("the centre line was taken as a profile")
except RuntimeError:
    pass
print("loft centerline: OK")
