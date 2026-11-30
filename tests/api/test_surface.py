# SURFACE tab: Extrude, Revolve, Sweep, Loft, Patch, Offset, Stitch,
# Unstitch, Trim and Extend make and edit surface bodies (faces, no inside).
import json
import math
import tsr

cmd = tsr.run_command


def sk(name_plane, points, entities, offset=0.0):
    cmd("tsr.sketch.create", plane=name_plane, offset=offset,
        data=json.dumps({"points": points, "entities": entities, "constraints": []}))


def mp(name):
    return tsr.mass_properties(name)


def near(a, b, tol=1e-5):
    assert abs(a - b) < tol, (a, b)


def rect(offset=0.0):
    sk("XY", [[0, 0], [4, 0], [4, 3], [0, 3]],
       [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
        {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}], offset)


# An open line swept up: one flat face 40 x 20 mm, no volume.
sk("XY", [[0, 0], [4, 0]], [{"type": "line", "p": [0, 1]}])
cmd("tsr.surface.extrude", distance=2.0)
m = mp("Body1")
assert m["surface"] and m["solids"] == 0 and m["faces"] == 1, m
near(m["area"], 8.0)
near(m["volume"], 0.0)
# Symmetric: half each way.
f = tsr.features()[-1]
tsr.edit_feature(f["id"], direction="Symmetric", distance=1.0)
lo, hi = tsr.bounding_box("Body1")
near(lo[2], -1.0)
near(hi[2], 1.0)

# A closed rectangle swept: an open tube of four walls.
tsr.new_document()
rect()
cmd("tsr.surface.extrude", distance=1.0)
m = mp("Body1")
assert m["surface"] and m["faces"] == 4, m
near(m["area"], 14.0)
# Patch the bottom from the sketch, the top from the tube's edges: stitched, a solid.
cmd("tsr.surface.patch", source="Sketch", sketch="Sketch1")
near(mp("Body2")["area"], 12.0)
cmd("tsr.surface.patch", source="Edges", body="Body1", edges="2,0,1;4,1.5,1;2,3,1;0,1.5,1")
near(mp("Body3")["area"], 12.0)
cmd("tsr.surface.stitch", bodies="Body1;Body2;Body3")
m = mp("Body1")
assert m["solids"] == 1 and not m["surface"], m
near(m["volume"], 12.0)
for gone in ("Body2", "Body3"):   # stitched into Body1
    try:
        mp(gone)
        raise AssertionError(gone + " still there")
    except RuntimeError:
        pass
# Unstitch: six faces, six surface bodies.
cmd("tsr.surface.unstitch", body="Body1")
names = [n for n in ("Body1", "Body2", "Body3", "Body4", "Body5", "Body6")]
total = 0.0
for n in names:
    m = mp(n)
    assert m["surface"] and m["faces"] == 1, (n, m)
    total += m["area"]
near(total, 2 * 12 + 14)

# Trim: the 40 x 20 face cut by the plane x = 10 mm, the left piece removed.
tsr.new_document()
sk("XY", [[0, 0], [4, 0]], [{"type": "line", "p": [0, 1]}])
cmd("tsr.surface.extrude", distance=2.0)
cmd("tsr.construct.offsetPlane", plane="YZ", distance=1.0)
cmd("tsr.surface.trim", body="Body1", toolType="Plane", plane="Plane1", points="0.5,0,1")
near(mp("Body1")["area"], 6.0)
lo, hi = tsr.bounding_box("Body1")
near(lo[0], 1.0)
# Extend the right edge by 10 mm.
cmd("tsr.surface.extend", body="Body1", edges="4,0,1", distance=1.0)
near(mp("Body1")["area"], 8.0)
lo, hi = tsr.bounding_box("Body1")
near(hi[0], 5.0)

# Tangent extend keeps the face's trims: a 40 x 20 patch with a 10 mm hole,
# its right edge carried on 10 mm; the hole stays.
import math as _m
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=2.0, height=1.0)
cmd("tsr.primitive.cylinder", diameter=1.0, height=3.0, x=2.0, y=1.0, z=-1.0, operation="Cut")
cmd("tsr.surface.unstitch", body="Body1")
top = None
for i in range(1, 12):
    try:
        lo, hi = tsr.bounding_box("Body%d" % i)
    except RuntimeError:
        continue
    if abs(lo[2] - 1.0) < 1e-6 and abs(hi[2] - 1.0) < 1e-6:
        top = "Body%d" % i
near(mp(top)["area"], 8.0 - _m.pi * 0.25)
cmd("tsr.surface.extend", body=top, edges="4,1,1", distance=1.0, extendType="Tangent")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
near(mp(top)["area"], 10.0 - _m.pi * 0.25)
lo, hi = tsr.bounding_box(top)
near(hi[0], 5.0)

# Offset: the top of a box, 5 mm up, as a surface.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=3.0, height=2.0)
cmd("tsr.surface.offset", body="Body1", faces="2,1.5,2", distance=0.5)
m = mp("Body2")
assert m["surface"], m
near(m["area"], 12.0)
lo, hi = tsr.bounding_box("Body2")
near(lo[2], 2.5)

# Revolve: a line 10 mm from the Y axis, 20 mm long, a full turn: a cylinder wall.
tsr.new_document()
sk("XY", [[0, 0], [1, 0], [1, 2]], [{"type": "line", "p": [1, 2]}])   # point 0 is the sketch origin
cmd("tsr.surface.revolve", axis="Y")
near(mp("Body1")["area"], 4 * math.pi, 1e-4)

# Loft (ruled) between two lines 20 mm apart: a flat face.
tsr.new_document()
sk("XY", [[0, 0], [4, 0]], [{"type": "line", "p": [0, 1]}])
sk("XY", [[0, 0], [4, 0]], [{"type": "line", "p": [0, 1]}], offset=2.0)
cmd("tsr.surface.loft", sections="Sketch1;Sketch2", transition="Ruled")
near(mp("Body1")["area"], 8.0)

# Sweep: a 10 mm line along a 20 mm path square to it.
tsr.new_document()
sk("XY", [[0, 0], [1, 0]], [{"type": "line", "p": [0, 1]}])
sk("XZ", [[0, 0], [0, 2]], [{"type": "line", "p": [0, 1]}])
cmd("tsr.surface.sweep", sketch="Sketch1", path="Sketch2")
near(mp("Body1")["area"], 2.0)

# Surfaces thicken into solids (Create > Thicken works on them too).
tsr.new_document()
sk("XY", [[0, 0], [4, 0]], [{"type": "line", "p": [0, 1]}])
cmd("tsr.surface.extrude", distance=2.0)
cmd("tsr.feature.thicken", body="Body1", faces="2,0,1", thickness=0.1, operation="New Body")
near(mp("Body2")["volume"], 0.8)
print("surface: OK")
