# Primitives drawn on a plane or flat face (as clicked in the canvas): X/Y in
# the plane, the height along its normal, either way.
import tsr

cmd = tsr.run_command


def bb(name):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


# On the ground, upward and downward.
cmd("tsr.primitive.box", length=2.0, width=1.0, height=3.0, x=1.0, y=1.0, plane="XY")
assert bb("Body1") == [1, 1, 0, 3, 2, 3], bb("Body1")
cmd("tsr.primitive.box", length=2.0, width=1.0, height=-3.0, x=5.0, y=1.0, plane="XY")
assert bb("Body2") == [5, 1, -3, 7, 2, 0], bb("Body2")

# On the side plane XZ: its normal is world -Y (Tessera's sketch planes).
cmd("tsr.primitive.cylinder", diameter=2.0, height=1.0, x=10.0, y=0.0, plane="XZ")
lo, hi = tsr.bounding_box("Body3")
assert abs(hi[1] - lo[1] - 1.0) < 1e-6 and abs(hi[0] - lo[0] - 2.0) < 1e-6 and abs(hi[2] - lo[2] - 2.0) < 1e-6, (lo, hi)

# On the top face of the first box, joined to it: it follows the face.
cmd("tsr.primitive.cylinder", diameter=0.5, height=1.0, x=2.0, y=1.5, plane="face:Body1|2,1.5,3",
    operation="Join", target="Body1")
lo, hi = tsr.bounding_box("Body1")
assert abs(hi[2] - 4.0) < 1e-6, (lo, hi)

# A cone with its point downward from the plane.
cmd("tsr.primitive.cone", diameter=1.0, top=0.0, height=-2.0, x=20.0, y=0.0, plane="XY")
lo, hi = tsr.bounding_box("Body4")
assert abs(lo[2] + 2.0) < 1e-6 and abs(hi[2]) < 1e-6, (lo, hi)

# The world-axis form still works, and a height of 0 is refused.
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=30.0)
try:
    cmd("tsr.primitive.box", length=1.0, width=1.0, height=0.0)
    raise SystemExit("zero height accepted")
except RuntimeError as e:
    assert "Height" in str(e), e
print("primitive plane: OK")
