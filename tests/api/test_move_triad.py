# Move/Copy as the familiar Free Move: X / Y / Z distances and X / Y / Z
# angles (turned about the body's centre, X then Y then Z, then moved);
# designs made with the old Rotate about / Angle keep working.
import math
import tsr

cmd = tsr.run_command


def box(name="Body1"):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


def near(a, b):
    assert all(abs(x - y) < 1e-6 for x, y in zip(a, b)), (a, b)


cmd("tsr.primitive.box", length=2.0, width=1.0, height=1.0)            # centre (1, 0.5, 0.5)
cmd("tsr.feature.move", zAngle=math.pi / 2)
m = tsr.features()[-1]
assert m["error"] == "", m
near(box(), [0.5, -0.5, 0, 1.5, 1.5, 1])                               # 2 long along Y now, about the centre
tsr.edit_feature(m["id"], x=3.0, z=-1.0)
near(box(), [3.5, -0.5, -1, 4.5, 1.5, 0])
# X then Z: the long side ends up along Y still; a turn about Y first lays it along Z.
tsr.edit_feature(m["id"], x=0.0, z=0.0, zAngle=0.0, yAngle=math.pi / 2)
near(box(), [0.5, 0, -0.5, 1.5, 1, 1.5])
tsr.edit_feature(m["id"], xAngle=math.pi / 2, yAngle=0.0)
near(box(), [0, 0, 0, 2, 1, 1])                                        # 1 x 1 section: unchanged box
# A copy keeps the original.
tsr.edit_feature(m["id"], xAngle=0.0, y=2.0, copy=True)
near(box("Body1"), [0, 0, 0, 2, 1, 1])
near(box("Body2"), [0, 2, 0, 2, 3, 1])

# Made before: Rotate about X by 90 degrees.
tsr.new_document()
cmd("tsr.primitive.box", length=1.0, width=2.0, height=1.0)            # centre (0.5, 1, 0.5)
cmd("tsr.feature.move", axis="X", angle=math.pi / 2)
near(box(), [0, 0.5, -0.5, 1, 1.5, 1.5])

# Several bodies move together, about their common centre.
tsr.new_document()
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0)                       # Body1 at 0..1
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=3.0)                # Body2 at 3..4
cmd("tsr.feature.move", bodies="Body1;Body2", moveType="Translate", z=2.0, zAngle=1.0)   # angles ignored
near(box("Body1"), [0, 0, 2, 1, 1, 3])
near(box("Body2"), [3, 0, 2, 4, 1, 3])
m = tsr.features()[-1]
tsr.edit_feature(m["id"], moveType="Free Move", z=0.0, zAngle=math.pi)      # half a turn about x = 2
near(box("Body1"), [3, 0, 0, 4, 1, 1])
near(box("Body2"), [0, 0, 0, 1, 1, 1])

# Rotate about a world axis through the origin.
tsr.edit_feature(m["id"], moveType="Rotate", zAngle=0.0, rotAxis="Z", rotAngle=math.pi / 2)
near(box("Body1"), [-1, 0, 0, 0, 1, 1])
near(box("Body2"), [-1, 3, 0, 0, 4, 1])

# Point to Point: a corner of Body1 onto a corner of Body2 (picks snap to vertices).
tsr.edit_feature(m["id"], bodies="Body1", moveType="Point to Point", points="1.01,1,1;3,0,0.02")
near(box("Body1"), [2, -1, -1, 3, 0, 0])
near(box("Body2"), [3, 0, 0, 4, 1, 1])
assert tsr.features()[-1]["error"] == ""

# Point to Position: the picked corner goes to the typed coordinates.
tsr.edit_feature(m["id"], bodies="Body1", moveType="Point to Position", points="1.01,1,1", posX=5.0, posY=4.0, posZ=3.0)
near(box("Body1"), [4, 3, 2, 5, 4, 3])
near(box("Body2"), [3, 0, 0, 4, 1, 1])
assert tsr.features()[-1]["error"] == ""
try:                                            # two points: refused
    tsr.edit_feature(m["id"], points="1,1,1;3,0,0")
    raise SystemExit("Point to Position took two points")
except RuntimeError:
    pass
print("move triad: OK")

# Set Pivot: Free Move angles turn about a picked vertex, not the centre.
tsr.new_document()
cmd("tsr.primitive.box", length=2.0, width=1.0, height=1.0)            # corner (0, 0, 0)
cmd("tsr.feature.move", zAngle=math.pi / 2, pivot="0.01,0,0")          # snaps to the corner
m = tsr.features()[-1]
assert m["error"] == "", m
near(box(), [-1, 0, 0, 0, 2, 1])
tsr.edit_feature(m["id"], pivot="")                                    # back to the centre
near(box(), [0.5, -0.5, 0, 1.5, 1.5, 1])
try:
    cmd("tsr.feature.move", zAngle=1.0, pivot="0,0,0;2,0,0")
    raise AssertionError("two pivots accepted")
except Exception as e:
    assert "Pivot" in str(e), e
