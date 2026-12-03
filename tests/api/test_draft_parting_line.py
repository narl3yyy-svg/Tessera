# Draft with a parting line, as in the familiar tool's Parting Line type:
# each face tilts about its own stretch of the line (picked body edges, or a
# sketch's curves carried onto the faces, which are split there).
import json
import math
import tsr

cmd = tsr.run_command
a, b = math.radians(5), math.radians(10)


def vol():
    return tsr.mass_properties("Body1")["volume"]


def half(angle):
    # One side face of a 2 cm cube, 1 cm of it tilted in about the line.
    return 0.5 * 1.0 ** 2 * math.tan(angle) * 2.0


def frustum_loss(angle):
    # All four sides tilted in over 1 cm from a 2 x 2 square.
    top = 2 - 2 * math.tan(angle)
    return 4.0 - (4.0 + top * top + 2 * top) / 3


# Split Face across all four sides of a cube at once: every side is cut
# (faces next to one another used to be left whole after the first).
cmd("tsr.primitive.box", length=2.0, width=2.0, height=2.0)
v0 = vol()
cmd("tsr.construct.offsetPlane", plane="XY", distance=1.0)
plane = tsr.features()[-1]["name"]
cmd("tsr.feature.splitFace", body="Body1", faces="2,1,1.5;0,1,1.5;1,0,1.5;1,2,1.5", plane=plane)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert tsr.mass_properties("Body1")["faces"] == 10, tsr.mass_properties("Body1")

# Parting Line: Edges, the cut on the +X side. Faces on both sides, 5 deg
# above and 10 deg below: each side narrows away from the line.
cmd("tsr.feature.draft", body="Body1", type="Parting Line: Edges", partingEdges="2,1,1", faces="2,1,1.5;2,1,0.5",
    plane="XY", sides="Two Sides", angle=a, angle2=b)
d = tsr.features()[-1]
assert d["error"] == "", d
assert abs(v0 - vol() - (half(a) + half(b))) < 1e-9, (v0 - vol(), half(a) + half(b))
lo, hi = tsr.bounding_box("Body1")
assert abs(hi[0] - 2) < 1e-9, hi                       # widest at the line
# One Side, no faces picked: the faces along the edge, only the one above tilts.
tsr.edit_feature(d["id"], sides="One Side", faces="")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert abs(v0 - vol() - half(a)) < 1e-9, (v0 - vol(), half(a))
# Symmetric.
tsr.edit_feature(d["id"], sides="Symmetric", faces="2,1,1.5;2,1,0.5")
assert abs(v0 - vol() - 2 * half(a)) < 1e-9, (v0 - vol(), 2 * half(a))
for _ in range(3):   # the two edits and the draft
    tsr.undo()

# Parting Line: Sketch: a line across the front at mid-height (an XZ sketch,
# carried along its normal through the body) splits all four sides; each
# side tilts about it, both ways (two frustums meeting at the line).
assert tsr.mass_properties("Body1")["faces"] == 10
tsr.undo()
assert tsr.mass_properties("Body1")["faces"] == 6
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [-1, 1], [3, 1]],
    "entities": [{"type": "line", "p": [1, 2]}], "constraints": []}))
sk = tsr.features()[-1]["name"]
cmd("tsr.feature.draft", body="Body1", type="Parting Line: Sketch", sketch=sk,
    faces="2,1,1.5;0,1,1.5;1,0,1.5;1,2,1.5", plane="XY", sides="Symmetric", angle=a)
d = tsr.features()[-1]
assert d["error"] == "", d
assert tsr.mass_properties("Body1")["faces"] == 10
assert abs(v0 - vol() - 2 * frustum_loss(a)) < 1e-9, (v0 - vol(), 2 * frustum_loss(a))
lo, hi = tsr.bounding_box("Body1")
assert abs(lo[0]) < 1e-9 and abs(hi[0] - 2) < 1e-9 and abs(hi[2] - 2) < 1e-9, (lo, hi)

# A slanted parting line (z from 0.5 to 1.5 across the front): every face
# still tilts about its own straight stretch of it.
tsr.undo()
tsr.undo()
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [-1, 0.25], [3, 1.75]],
    "entities": [{"type": "line", "p": [1, 2]}], "constraints": []}))
sk = tsr.features()[-1]["name"]
cmd("tsr.feature.draft", body="Body1", type="Parting Line: Sketch", sketch=sk,
    faces="2,1,1.5;0,1,1.5;1,0,1.5;1,2,1.5", plane="XY", sides="Symmetric", angle=a)
d = tsr.features()[-1]
assert d["error"] == "", d
assert 0 < v0 - vol() < 2 * frustum_loss(a) * 1.5, v0 - vol()

# Fixed Plane, as before, still the default.
tsr.undo()
cmd("tsr.feature.draft", body="Body1", faces="2,1,1.5", plane=plane, sides="Symmetric", angle=a)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert abs(v0 - vol() - 2 * half(a)) < 1e-9
print("draft parting line: OK")
