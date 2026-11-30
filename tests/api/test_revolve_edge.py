# Revolve about a straight body edge (Axis: Edge).
import json
import math
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-4):
    assert abs(a - b) < tol, (a, b)


# A 1 x 1 x 4 post standing at x 0..1, y 0..1; its edge at x = 0, y = 0 is the axis.
cmd("tsr.primitive.box", length=1.0, width=1.0, height=4.0)
# A 1 x 1 square on the XZ plane, from x = 2 to 3, z = 0 to 1, turned a full turn
# about the post's vertical edge at the origin: a ring of radii 2 and 3, height 1.
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [2, 0], [3, 0], [3, -1], [2, -1]],
    "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                 {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}],
    "constraints": []}))
cmd("tsr.feature.revolve", axis="Edge", axisEdge="0,0,2", operation="New Body")
m = tsr.mass_properties("Body2")
near(m["volume"], math.pi * (9 - 4) * 1)
f = tsr.features()[-1]
assert f["inputs"]["axisBody"] == "Body1", f["inputs"]
# The post moves: the ring follows the edge.
tsr.edit_feature(tsr.features()[0]["id"], x=1.0)
near(tsr.mass_properties("Body2")["volume"], math.pi * (2 ** 2 - 1 ** 2) * 1)
# A curved edge is refused.
tsr.new_document()
cmd("tsr.primitive.cylinder", diameter=1.0, height=1.0)
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [2, 0], [3, 0], [3, -1]],
    "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 1]}],
    "constraints": []}))
try:
    cmd("tsr.feature.revolve", axis="Edge", axisEdge="0.5,0,1", operation="New Body")
    raise AssertionError("revolved about a circle")
except RuntimeError as e:
    assert "straight" in str(e), e
print("revolve edge: OK")
