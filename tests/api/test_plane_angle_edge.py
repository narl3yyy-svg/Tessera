# Plane at Angle about a body edge, as in the familiar Construct menu: the plane
# goes through the edge, starting along the chosen plane, turned by the angle.
import math
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=2.0, width=2.0, height=1.0)                  # Body1
edge = "edge:Body1|1,0,1"                                                       # top front edge, along X

cmd("tsr.construct.planeAtAngle", plane="XY", axis="Edge or axis", line=edge, angle=0.0)          # Plane1
cmd("tsr.construct.planeAtAngle", plane="XY", axis="Edge or axis", line=edge, angle=math.radians(90))  # Plane2
cmd("tsr.construct.planeAtAngle", plane="XY", axis="Edge or axis", line=edge, angle=math.radians(30))  # Plane3

# A small box on each shows where the plane is (drawn on it: X/Y in it, Z its normal).
cmd("tsr.primitive.box", length=0.5, width=0.5, height=0.5, plane="Plane1")   # Body2
lo, hi = tsr.bounding_box("Body2")
assert abs(lo[2] - 1) < 1e-6 and abs(hi[2] - 1.5) < 1e-6, (lo, hi)           # on the top face's plane

cmd("tsr.primitive.box", length=0.5, width=0.5, height=0.5, plane="Plane2")   # Body3
lo, hi = tsr.bounding_box("Body3")
assert abs(hi[1] - lo[1] - 0.5) < 1e-6 and min(abs(lo[1]), abs(hi[1])) < 1e-6, (lo, hi)   # standing on y = 0
assert abs(hi[2] - lo[2] - 0.5) < 1e-6, (lo, hi)

# 30 degrees: the plane still holds the edge (a point on it stays on the plane).
cmd("tsr.primitive.cylinder", diameter=0.01, height=0.01, x=0.0, y=0.0, plane="Plane3")
feats = tsr.features()
assert all(f["error"] == "" for f in feats), feats

# The edge is found again when the box changes (made longer).
tsr.edit_feature(feats[0]["id"], length=3.0)
assert all(f["error"] == "" for f in tsr.features()), tsr.features()
print("plane at angle about an edge: OK")
