# Delete (faces): a hole's face removed, the block closes over it. Split Face:
# a face cut by a plane, the body's shape unchanged with one more face.
import tsr

cmd = tsr.run_command


def mp():
    return tsr.mass_properties("Body1")


cmd("tsr.primitive.box", length=4.0, width=4.0, height=2.0)
cmd("tsr.primitive.cylinder", diameter=1.0, height=4.0, x=2.0, y=2.0, z=-1.0, operation="Cut")
assert abs(mp()["volume"] - (32 - 3.141592653589793 * 0.25 * 2)) < 1e-6, mp()
holed = mp()["faces"]
cmd("tsr.feature.deleteFaces", body="Body1", faces="2.5,2,1")       # the hole's wall
assert abs(mp()["volume"] - 32) < 1e-6 and mp()["faces"] == 6, (mp(), holed)
try:
    cmd("tsr.feature.deleteFaces", body="Body1", faces="")
    raise AssertionError("no faces accepted")
except RuntimeError as e:
    assert "face" in str(e).lower(), e

# Split the top face along x = 20 mm.
cmd("tsr.construct.offsetPlane", plane="YZ", distance=2.0)
cmd("tsr.feature.splitFace", body="Body1", faces="1,1,2", plane="Plane1")
assert abs(mp()["volume"] - 32) < 1e-6 and mp()["faces"] == 7, mp()
try:
    cmd("tsr.construct.offsetPlane", plane="YZ", distance=10.0)
    cmd("tsr.feature.splitFace", body="Body1", faces="3,3,0", plane="Plane2")
    raise AssertionError("a plane missing the face was accepted")
except RuntimeError as e:
    assert "does not cross" in str(e), e
# Split Face by another body: a cylinder standing through the top of a box
# splits the top face along the circle where it crosses (the box keeps its shape).
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.primitive.cylinder", diameter=2.0, height=3.0, x=2.0, y=2.0, z=-1.0)
v = tsr.mass_properties("Body1")["volume"]
n = tsr.mass_properties("Body1")["faces"]
cmd("tsr.feature.splitFace", body="Body1", faces="0.5,0.5,1", tool="Body", toolBody="Body2")
assert tsr.mass_properties("Body1")["faces"] == n + 1, tsr.mass_properties("Body1")
assert abs(tsr.mass_properties("Body1")["volume"] - v) < 1e-9
# Extend Splitting Tool: a cylinder hanging above the box does not reach
# its top; carried on past its ends it rings the top all the same.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.primitive.cylinder", diameter=2.0, height=2.0, x=2.0, y=2.0, z=3.0)
n = tsr.mass_properties("Body1")["faces"]
try:
    cmd("tsr.feature.splitFace", body="Body1", faces="0.5,0.5,1", tool="Body", toolBody="Body2")
    raise AssertionError("a tool that misses split the face")
except RuntimeError as e:
    assert "does not cross" in str(e), e
cmd("tsr.feature.splitFace", body="Body1", faces="0.5,0.5,1", tool="Body", toolBody="Body2", extendTool=True)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert tsr.mass_properties("Body1")["faces"] == n + 1, tsr.mass_properties("Body1")
print("delete / split face: OK")
