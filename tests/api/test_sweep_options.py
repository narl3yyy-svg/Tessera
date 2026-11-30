# Sweep: Distance (part of the path), Taper Angle and Twist Angle.
import json
import math
import tsr

cmd = tsr.run_command


def sk(plane, points, entities):
    cmd("tsr.sketch.create", plane=plane,
        data=json.dumps({"points": points, "entities": entities, "constraints": []}))


def vol(name="Body1"):
    return tsr.mass_properties(name)["volume"]


def square_on_path():
    tsr.new_document()
    sk("XY", [[0, 0], [-0.5, -0.5], [0.5, -0.5], [0.5, 0.5], [-0.5, 0.5]],
       [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
        {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}])
    sk("XZ", [[0, 0], [0, 4]], [{"type": "line", "p": [0, 1]}])


square_on_path()
cmd("tsr.feature.sweep", sketch="Sketch1", path="Sketch2")
assert abs(vol() - 4.0) < 1e-6, vol()
f = tsr.features()[-1]
# Half the path.
tsr.edit_feature(f["id"], distance=0.5)
assert abs(vol() - 2.0) < 1e-3, vol()
# A quarter turn over the whole path: the same area all the way, so the same volume.
tsr.edit_feature(f["id"], distance=1.0, twist="90 deg")
assert abs(vol() - 4.0) < 0.04, vol()
lo, hi = tsr.bounding_box("Body1")
assert abs(abs(hi[2] - lo[2]) - 4.0) < 1e-3, (lo, hi)
# The far end turned 90 degrees: still a square at the top, but the middle is turned
# 45 degrees, reaching out to the half diagonal.
assert hi[0] > 0.6, hi

# Taper: a round rod widening by 5 degrees: a cone frustum.
tsr.new_document()
sk("XY", [[0, 0]], [{"type": "circle", "c": 0, "r": 0.5}])
sk("XZ", [[0, 0], [0, 4]], [{"type": "line", "p": [0, 1]}])
cmd("tsr.feature.sweep", sketch="Sketch1", path="Sketch2", taper="5 deg")
r1, r2 = 0.5, 0.5 + 4 * math.tan(math.radians(5))
frustum = math.pi * 4 / 3 * (r1 * r1 + r1 * r2 + r2 * r2)
assert abs(vol() - frustum) < 0.005 * frustum, (vol(), frustum)
try:
    tsr.edit_feature(tsr.features()[-1]["id"], taper="-30 deg")   # closes up before the end
    raise AssertionError("a taper that closes the profile was accepted")
except RuntimeError:
    pass
print("sweep options: OK")

# Along body edges: a 4 mm round bar swept along a box's bottom front edge
# (40 mm), as a new body.
import json as _json
import math as _math
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.sketch.create", plane="YZ", data=_json.dumps({
    "points": [[0, 0], [0.2, 0]], "entities": [{"type": "circle", "c": 0, "r": 0.2}], "constraints": []}))
cmd("tsr.feature.sweep", sketch="Sketch1", pathType="Edges", pathEdges="2,0,0", operation="New Body")
f = tsr.features()[-1]
assert f["error"] == "" and f["inputs"]["pathBody"] == "Body1", f
assert abs(tsr.mass_properties("Body2")["volume"] - _math.pi * 0.04 * 4) < 1e-6, tsr.mass_properties("Body2")
try:
    cmd("tsr.feature.sweep", sketch="Sketch1", pathType="Edges", operation="New Body")
    raise AssertionError("swept along no edges")
except RuntimeError as e:
    assert "Path edges" in str(e), e
print("sweep along edges: OK")
