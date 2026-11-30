# Revolve, fillet and chamfer through the API, with parametric replay.
import json
import math
import tsr
import adsk.core
import adsk.fusion

root = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).rootComponent

# Revolve: a 10 x 10 mm square 10 mm from the Z axis, drawn on the front (XZ)
# plane, turned 360 deg about the sketch Y axis (= world Z): a square ring.
ring = {
    "points": [[0, 0], [1, 0], [2, 0], [2, 1], [1, 1]],
    "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                 {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}],
}
tsr.run_command("tsr.sketch.create", plane="XZ", data=json.dumps(ring))
tsr.run_command("tsr.feature.revolve")
assert root.bRepBodies.count == 1
v = root.bRepBodies.item(0).volume
assert abs(v - math.pi * (4 - 1) * 1) < 1e-6, v

# Half turn, symmetric: half the volume.
f = tsr.features()
tsr.edit_feature(f[1]["id"], angle=math.pi, direction="Symmetric")
assert abs(root.bRepBodies.item(0).volume - v / 2) < 1e-6

# Revolving across the axis is refused with a clear message.
cross = {"points": [[0, 0], [-1, 0], [1, 0], [1, 1], [-1, 1]],
         "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                      {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}]}
tsr.run_command("tsr.sketch.create", plane="XZ", data=json.dumps(cross))
try:
    tsr.run_command("tsr.feature.revolve")
except RuntimeError as e:
    assert "axis" in str(e), e
else:
    raise AssertionError("profile across the axis accepted")

# Fillet and chamfer on a box; edges picked by points on them.
tsr.new_document()
tsr.run_command("tsr.primitive.box", length=2.0, width=2.0, height=2.0)
tsr.run_command("tsr.feature.fillet", edges="1,0,2", radius=0.5)
tsr.run_command("tsr.feature.chamfer", edges="0,1,0;2,1,0", distance=0.25)
fs = tsr.features()
assert [x["name"] for x in fs] == ["Box1", "Fillet1", "Chamfer1"], fs
assert fs[1]["inputs"]["body"] == "Body1"
vol = root.bRepBodies.item(0).volume
expected = 8 - (0.25 - math.pi * 0.25 / 4) * 2 - 2 * (0.5 * 0.0625 * 2)
assert abs(vol - expected) < 1e-6, (vol, expected)

# Make the box taller: the fillet and chamfers are replayed on the new edges.
tsr.edit_feature(fs[0]["id"], height=3.0)
assert all(x["error"] == "" for x in tsr.features()), tsr.features()
assert abs(root.bRepBodies.item(0).volume - (expected + 4)) < 1e-6

# A fillet that cannot fit reports an error instead of breaking the body.
try:
    tsr.run_command("tsr.feature.fillet", edges="1,2,3", radius=5.0)   # back top edge
except RuntimeError as e:
    assert "too large" in str(e), e
else:
    raise AssertionError("oversized fillet accepted")
print("api fillet/chamfer/revolve: OK")

# --- Variable radius: 2 mm at one end of a 40 mm edge, 6 mm at the other.
# Material removed: about (1 - pi/4) times the integral of r^2 along it.
import math as _m
tsr.new_document()
tsr.run_command("tsr.primitive.box", length=4.0, width=4.0, height=2.0)
tsr.run_command("tsr.feature.fillet", edges="2,0,2", radius=0.2, radiusType="Variable", endRadius=0.6)
f = tsr.features()[-1]
assert f["error"] == "", f
removed = 32 - tsr.mass_properties("Body1")["volume"]
approx = 4 * (0.2 ** 2 + 0.2 * 0.6 + 0.6 ** 2) / 3 * (1 - _m.pi / 4)
assert 4 * 0.2 ** 2 * (1 - _m.pi / 4) < removed < 4 * 0.6 ** 2 * (1 - _m.pi / 4), removed
assert abs(removed - approx) < 0.05 * approx, (removed, approx)
# Back to constant: the end radius is ignored.
tsr.edit_feature(f["id"], radiusType="Constant")
assert abs(32 - tsr.mass_properties("Body1")["volume"] - 4 * 0.04 * (1 - _m.pi / 4)) < 1e-6
print("variable fillet: OK")

# Revolve about any line of the sketch, by its number: a 10 x 20 mm
# rectangle at x = 20 mm about its bottom line (1) makes a 20 mm radius disc
# 10 mm thick; about its left line (4), a 10 mm radius rod 20 mm long.
import json as _json
for line, vol in ((1, _m.pi * 2 ** 2 * 1), (4, _m.pi * 1 ** 2 * 2)):
    tsr.new_document()
    tsr.run_command("tsr.sketch.create", plane="XY", data=_json.dumps({
        "points": [[0, 0], [2, 0], [3, 0], [3, 2], [2, 2]],
        "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                     {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}], "constraints": []}))
    tsr.run_command("tsr.feature.revolve", axis="Sketch line", axisLine=line)
    assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
    assert abs(tsr.mass_properties("Body1")["volume"] - vol) < 1e-6, (line, tsr.mass_properties("Body1"))
try:
    tsr.run_command("tsr.feature.revolve", axis="Sketch line", axisLine=7)
    raise AssertionError("a seventh line accepted")
except RuntimeError as e:
    assert "4 line(s)" in str(e), e
print("revolve about a sketch line: OK")
