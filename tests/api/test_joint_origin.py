# Joint Origin: a saved place on a body (with offsets, angle and flip) that
# joints take by name.
import tsr

cmd = tsr.run_command


def box(name):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


def near(a, b):
    assert all(abs(x - y) < 1e-6 for x, y in zip(a, b)), (a, b)


cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                      # Body1: plate, top at z = 1
cmd("tsr.primitive.box", length=1.0, width=2.0, height=3.0, x=10.0, y=10.0)     # Body2: block
cmd("tsr.assemble.newComponent", name="Plate", bodies="Body1")
cmd("tsr.assemble.newComponent", name="Block", bodies="Body2")

# A joint origin on the plate's top face, moved 10 mm along its X.
cmd("tsr.assemble.jointOrigin", origin="Body1|face|2,2,1", offsetX=1.0)
jo = tsr.features()[-1]
assert jo["name"] == "JointOrigin1" and jo["error"] == "", jo
cmd("tsr.assemble.joint", origin1="Body2|face|10.5,11,0", origin2="JointOrigin1", type="Rigid")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
# The block's footprint centre lands at (2 +- 1, 2) on the plate's top; the
# origin's X lies in the face, so the block moved 10 mm one way along x or y.
b = box("Body2")
assert abs(b[2] - 1) < 1e-6, b
cx, cy = (b[0] + b[3]) / 2, (b[1] + b[4]) / 2
assert abs(abs(cx - 2) + abs(cy - 2) - 1) < 1e-6, (cx, cy)

# Offset Z lifts it; editing the origin moves the jointed block.
tsr.edit_feature(jo["id"], offsetX=0.0, offsetZ=0.5)
near(box("Body2")[2:3], [1.5])
cx, cy = [(box("Body2")[i] + box("Body2")[i + 3]) / 2 for i in (0, 1)]
assert abs(cx - 2) < 1e-6 and abs(cy - 2) < 1e-6, (cx, cy)
# Flip: Z into the plate, so the block hangs below the lifted point.
tsr.edit_feature(jo["id"], flip=True)
near(box("Body2")[2:3], [1.5 - 3])
# Angle turns the footprint a quarter turn (1 x 2 becomes 2 x 1).
tsr.edit_feature(jo["id"], flip=False, angle="90 deg")
b = box("Body2")
w1, w2 = b[3] - b[0], b[4] - b[1]
tsr.edit_feature(jo["id"], angle="0 deg")
b0 = box("Body2")
assert abs(w1 - (b0[4] - b0[1])) < 1e-6 and abs(w2 - (b0[3] - b0[0])) < 1e-6, (b, b0)

# The joint origin follows its plate.
tsr.edit_feature(tsr.features()[0]["id"], height=2.0)
near(box("Body2")[2:3], [2.5])

# A missing joint origin name is explained.
try:
    cmd("tsr.assemble.joint", origin1="Body2|face|10.5,11,0", origin2="JointOrigin7", type="Rigid")
    raise AssertionError("a missing joint origin was accepted")
except RuntimeError:
    pass
# Between Two Faces: midway between a slot's two sides.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=2.0, height=2.0)                      # Body1
cmd("tsr.primitive.box", length=1.0, width=4.0, height=1.0, x=1.5, y=-1.0, z=1.0, operation="Cut", target="Body1")
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=10.0)               # Body2: a key
cmd("tsr.assemble.newComponent", name="Base", bodies="Body1")
cmd("tsr.assemble.newComponent", name="Key", bodies="Body2")
cmd("tsr.assemble.jointOrigin", mode="Between Two Faces", origin="Body1|face|1.5,1,1.5", origin2="Body1|face|2.5,1,1.5")
cmd("tsr.assemble.joint", origin1="Body2|face|10,0.5,0.5", origin2="JointOrigin1", type="Rigid")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
lo, hi = tsr.bounding_box("Body2")
assert abs(lo[0] - 2.0) < 1e-6, (lo, hi)   # its face on the slot's middle plane (x = 20 mm)
print("joint origin: OK")
