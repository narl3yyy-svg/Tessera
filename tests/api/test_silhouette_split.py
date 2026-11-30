# Silhouette Split, as in the familiar Modify menu: round faces split where
# their outline lies seen along a direction; or the body cut in two there.
import math
import tsr

cmd = tsr.run_command


def faces(body="Body1"):
    return tsr.mass_properties(body)["faces"]


# A cylinder lying along X (radius 1, axis at z = 1), seen from above (XY):
# its round side splits along its widest line, top half and bottom half.
cmd("tsr.primitive.cylinder", diameter=2.0, height=4.0, axis="X", z=1.0)
v0 = tsr.mass_properties("Body1")["volume"]
n0 = faces()
cmd("tsr.feature.silhouetteSplit", body="Body1", faces="2,0,2", direction="XY")
s = tsr.features()[-1]
assert s["error"] == "", s
assert faces() > n0 and abs(tsr.mass_properties("Body1")["volume"] - v0) < 1e-9, (faces(), n0)
# Split Solid Body: two half cylinders, one above z = 1 and one below.
tsr.edit_feature(s["id"], operation="Split Solid Body")
lo1, hi1 = tsr.bounding_box("Body1")
lo2, hi2 = tsr.bounding_box("Body2")
assert sorted([round(lo1[2], 6), round(lo2[2], 6)]) == [0, 1] and sorted([round(hi1[2], 6), round(hi2[2], 6)]) == [1, 2]
half = math.pi * 4 / 2
for b in ("Body1", "Body2"):
    assert abs(tsr.mass_properties(b)["volume"] - half) < 1e-9

# A sphere seen from the front (XZ): split along its outline in the XZ plane.
tsr.new_document()
cmd("tsr.primitive.sphere", diameter=4.0)
cmd("tsr.feature.silhouetteSplit", body="Body1", faces="0,0,2", direction="XZ", operation="Split Solid Body")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert abs(tsr.mass_properties("Body2")["volume"] - 4 / 3 * math.pi * 8 / 2) < 1e-6

# A cone (40 mm across, 40 mm high) seen from the front: its outline is the
# two lines through the apex in the XZ plane, so it splits into two halves.
tsr.new_document()
cmd("tsr.primitive.cone", diameter=4.0, height=4.0)
cmd("tsr.feature.silhouetteSplit", body="Body1", faces="1,0,2", direction="XZ", operation="Split Solid Body")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
for b in ("Body1", "Body2"):
    assert abs(tsr.mass_properties(b)["volume"] - math.pi * 4 * 4 / 3 / 2) < 1e-6, tsr.mass_properties(b)
# Seen down its axis it has no side outline.
try:
    tsr.edit_feature(tsr.features()[-1]["id"], direction="XY")
    raise AssertionError("split a cone seen along its axis")
except RuntimeError as e:
    assert "cone's axis" in str(e), e

# Seen straight along a cylinder's axis, or on a flat face: explained.
tsr.new_document()
cmd("tsr.primitive.cylinder", diameter=2.0, height=2.0)
for faces_, why in [("1,0,1", "along the cylinder's axis"), ("0,0,2", "so far")]:
    try:
        cmd("tsr.feature.silhouetteSplit", body="Body1", faces=faces_, direction="XY")
    except RuntimeError as e:
        assert why in str(e), e
    else:
        raise AssertionError("split %s" % faces_)
# A torus (ring 40 mm across, tube 10 mm) seen from above, along its axis:
# the outline is its equator, so it splits into top and bottom halves.
# From the front its outline is not flat: explained.
tsr.new_document()
cmd("tsr.primitive.torus", diameter=4.0, section=1.0)
ring = tsr.mass_properties("Body1")["volume"]
cmd("tsr.feature.silhouetteSplit", body="Body1", faces="2.5,0,0", direction="XY", operation="Split Solid Body")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
for b in ("Body1", "Body2"):
    assert abs(tsr.mass_properties(b)["volume"] - ring / 2) < 1e-6, tsr.mass_properties(b)
try:
    tsr.edit_feature(tsr.features()[-1]["id"], direction="XZ")
    raise AssertionError("split a torus seen from its side")
except RuntimeError as e:
    assert "along its axis" in str(e), e
# A free-form face: a vase turned from a spline. Seen from above its outline
# is its widest circle, so its side splits in two (Split Faces only).
import json
tsr.new_document()
prof = {"points": [[0, 0], [1, 0], [1.6, 1], [1, 2], [0, 2]],
        "entities": [{"type": "line", "p": [0, 1]}, {"type": "spline", "fit": [1, 2, 3]},
                     {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 0]}]}
cmd("tsr.sketch.create", plane="XZ", data=json.dumps(prof))
cmd("tsr.feature.revolve", axis="Z", angle=2 * math.pi)
n0, v0 = faces(), tsr.mass_properties("Body1")["volume"]
cmd("tsr.feature.silhouetteSplit", body="Body1", faces="1.6,0,1", direction="XY")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert faces() == n0 + 1 and abs(tsr.mass_properties("Body1")["volume"] - v0) < 1e-9, (faces(), n0)
try:
    tsr.edit_feature(tsr.features()[-1]["id"], operation="Split Solid Body")
    raise AssertionError("cut a body along a free-form outline")
except RuntimeError as e:
    assert "free-form" in str(e), e
print("silhouette split: OK")
