# SURFACE tab: Ruled strips leaving edges, Reverse Normal and Untrim.
import json
import math
import tsr

cmd = tsr.run_command


def mp(name):
    return tsr.mass_properties(name)


def near(a, b, tol=1e-5):
    assert abs(a - b) < tol, (a, b)


def wall():
    # A 40 x 20 mm wall in the XZ plane (y = 0), z from 0 to 2.
    tsr.new_document()
    cmd("tsr.sketch.create", plane="XY",
        data=json.dumps({"points": [[0, 0], [4, 0]], "entities": [{"type": "line", "p": [0, 1]}], "constraints": []}))
    cmd("tsr.surface.extrude", distance=2.0)


# Tangent from the top edge: the wall carried on 10 mm higher.
wall()
cmd("tsr.surface.ruled", body="Body1", edges="2,0,2", distance=1.0)
m = mp("Body2")
assert m["surface"], m
near(m["area"], 4.0)
lo, hi = tsr.bounding_box("Body2")
near(lo[2], 2.0)
near(hi[2], 3.0)
near(hi[1] - lo[1], 0.0)
# Normal: square to the wall, 10 mm across in Y at the top.
f = tsr.features()[-1]
tsr.edit_feature(f["id"], ruledType="Normal")
lo, hi = tsr.bounding_box("Body2")
near(hi[1] - lo[1], 1.0)
near(hi[2] - lo[2], 0.0)
near(mp("Body2")["area"], 4.0)
# Tangent turned 90 degrees: the same as Normal (one side or the other).
tsr.edit_feature(f["id"], ruledType="Tangent", angle="90 deg")
lo, hi = tsr.bounding_box("Body2")
near(hi[1] - lo[1], 1.0)
near(hi[2] - lo[2], 0.0)
# 30 degrees: rises 10 * cos 30, leans 10 * sin 30.
tsr.edit_feature(f["id"], angle="30 deg")
lo, hi = tsr.bounding_box("Body2")
near(hi[2] - lo[2], math.cos(math.radians(30)), 1e-4)
near(hi[1] - lo[1], 0.5, 1e-4)
# Direction: every ruling along the XY plane's normal (Z); at 0 deg the strip
# carries straight up, at 30 deg it leans away from the face.
tsr.edit_feature(f["id"], ruledType="Direction", direction="XY", angle=0.0)
lo, hi = tsr.bounding_box("Body2")
near(hi[2] - lo[2], 1.0)          # straight up, along Z
near(hi[1] - lo[1], 0.0)
tsr.edit_feature(f["id"], angle="30 deg")   # tilted away from the face
lo, hi = tsr.bounding_box("Body2")
near(hi[2] - lo[2], math.cos(math.radians(30)), 1e-4)
near(hi[1] - lo[1], 0.5, 1e-4)
# Along the XZ plane's normal (Y): flat out from the top edge, like Normal.
tsr.edit_feature(f["id"], direction="XZ", angle=0.0)
lo, hi = tsr.bounding_box("Body2")
near(hi[1] - lo[1], 1.0)
near(hi[2] - lo[2], 0.0)
near(lo[2], 2.0)

# A curved edge: the top of a cylinder wall, Normal outward, makes a ring.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY",
    data=json.dumps({"points": [[0, 0], [1, 0]], "entities": [{"type": "circle", "c": 0, "r": 1.0}],
                     "constraints": []}))
cmd("tsr.surface.extrude", distance=1.0)
cmd("tsr.surface.ruled", body="Body1", edges="1,0,1", ruledType="Normal", distance=0.5)
area = mp("Body2")["area"]
ring = math.pi * (1.5 ** 2 - 1.0)
assert abs(area - ring) < 0.01 * ring or abs(area - math.pi * (1 - 0.25)) < 0.01, area

# Reverse Normal: Thicken grows to the other side afterwards.
wall()
cmd("tsr.feature.thicken", body="Body1", faces="2,0,1", thickness=0.1, operation="New Body")
lo1, hi1 = tsr.bounding_box("Body2")
wall()
cmd("tsr.surface.reverseNormal", body="Body1")
cmd("tsr.feature.thicken", body="Body1", faces="2,0,1", thickness=0.1, operation="New Body")
lo2, hi2 = tsr.bounding_box("Body2")
near(lo1[1], -hi2[1])
assert abs(lo1[1] - lo2[1]) > 0.05, (lo1, lo2)
# Solids cannot be turned over.
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0)
try:
    cmd("tsr.surface.reverseNormal", body="Body3")
    raise AssertionError("a solid was reversed")
except RuntimeError:
    pass

# Untrim: the top face of a box with a hole gets its hole back filled.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=3.0, height=2.0)
cmd("tsr.primitive.cylinder", diameter=1.0, height=4.0, x=2.0, y=1.5, z=-1.0, operation="Cut")
cmd("tsr.surface.unstitch", body="Body1")
top = None
for i in range(1, 12):
    b = "Body%d" % i
    try:
        lo, hi = tsr.bounding_box(b)
    except RuntimeError:
        continue
    if abs(lo[2] - 2.0) < 1e-6 and abs(hi[2] - 2.0) < 1e-6:
        top = b
assert top
near(mp(top)["area"], 12.0 - math.pi * 0.25, 1e-4)
cmd("tsr.surface.untrim", body=top)
near(mp(top)["area"], 12.0, 1e-4)
try:
    cmd("tsr.surface.untrim", body=top)   # no holes left
    raise AssertionError("untrimmed a face with no holes")
except RuntimeError:
    pass

# Untrim All: half a cylinder wall back to the whole turn.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY",
    data=json.dumps({"points": [[0, 0], [1, 0], [1, 2]], "entities": [{"type": "line", "p": [1, 2]}],
                     "constraints": []}))
cmd("tsr.surface.revolve", axis="Y", angle="180 deg")
near(mp("Body1")["area"], 2 * math.pi, 1e-4)
cmd("tsr.surface.untrim", body="Body1", loops="All")
near(mp("Body1")["area"], 4 * math.pi, 1e-3)
# Patch, Tangent: the top of a cone wall (radius 10 to 20 mm) closed so it
# carries on the cone's slope, dipping into a bowl instead of a flat disc.
tsr.new_document()
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [1, 0], [2, 1]], "entities": [{"type": "line", "p": [1, 2]}], "constraints": []}))
cmd("tsr.surface.revolve", axis="Z")
cmd("tsr.surface.patch", source="Edges", body="Body1", edges="2,0,1")
near(mp("Body2")["area"], math.pi * 4, 1e-6)
cmd("tsr.surface.patch", source="Edges", body="Body1", edges="2,0,1", continuity="Tangent")
assert mp("Body3")["area"] > math.pi * 4 * 1.1, mp("Body3")
assert tsr.bounding_box("Body3")[0][2] < 0.5, tsr.bounding_box("Body3")
# Operation Join: a second wall extruded from a line that meets the first is
# stitched onto it, one surface body of two faces.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0]], "entities": [{"type": "line", "p": [0, 1]}], "constraints": []}))
cmd("tsr.surface.extrude", distance=2.0)
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3]], "entities": [{"type": "line", "p": [1, 2]}], "constraints": []}))
cmd("tsr.surface.extrude", sketch="Sketch2", distance=2.0, surfaceOp="Join", surfaceTarget="Body1")
m = mp("Body1")
assert m["faces"] == 2 and m["surface"], m
near(m["area"], 8.0 + 6.0)
try:
    tsr.bounding_box("Body2")
    raise AssertionError("a join made a new body")
except RuntimeError:
    pass
# Patch with a guide curve (Fill): an open box's top filled through an arch
# 10 mm above the rim across its middle.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}], "constraints": []}))
cmd("tsr.surface.extrude", distance=1.0)
cmd("tsr.construct.offsetPlane", plane="XZ", distance=-1.5)                       # y = 15 mm
cmd("tsr.sketch.create", plane="Plane1", data=json.dumps({
    "points": [[0, 1], [2, 2], [4, 1]], "entities": [{"type": "spline", "fit": [0, 1, 2]}], "constraints": []}))
cmd("tsr.surface.patch", source="Edges", body="Body1", edges="2,0,1;4,1.5,1;2,3,1;0,1.5,1", guides="Sketch2")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert mp("Body2")["area"] > 13.0, mp("Body2")
assert abs(tsr.bounding_box("Body2")[1][2] - 2.0) < 0.05, tsr.bounding_box("Body2")
print("surface ruled: OK")
