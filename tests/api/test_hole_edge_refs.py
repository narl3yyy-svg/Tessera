# Hole dimensioned to edges: the first hole sits a given distance from one or
# two straight edges of its face, and stays there when the distance is edited.
import math
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=3.0, width=3.0, height=2.0)
V = 18.0
r = 0.25
vc = math.pi * r * r * 2.0


def centre():
    # Where the hole is, from the centre of mass of what is left.
    m = tsr.mass_properties("Body1")
    cx, cy, _ = m["center"]
    rest = m["volume"]
    return ((V * 1.5 - rest * cx) / (V - rest), (V * 1.5 - rest * cy) / (V - rest))


# Placed in the middle, 10 mm from the x = 0 edge and 5 mm from the y = 0 edge.
cmd("tsr.feature.hole", placement="On Face", points="1.5,1.5,2", target="Body1", extent="All", diameter=2 * r,
    edgeRefs="0,1.5,2;1.5,0,2", edgeDistance1=1.0, edgeDistance2=0.5)
f = tsr.features()[-1]
assert f["error"] == "", f
assert abs(tsr.mass_properties("Body1")["volume"] - (V - vc)) < 1e-6
x, y = centre()
assert abs(x - 1.0) < 1e-4 and abs(y - 0.5) < 1e-4, (x, y)

# Editing a distance moves the hole.
tsr.edit_feature(f["id"], edgeDistance1=2.0)
x, y = centre()
assert abs(x - 2.0) < 1e-4 and abs(y - 0.5) < 1e-4, (x, y)

# Distance 0: as placed; the measured distances are kept with the feature.
tsr.undo()
tsr.undo()
cmd("tsr.feature.hole", placement="On Face", points="1.2,0.8,2", target="Body1", extent="All", diameter=2 * r,
    edgeRefs="0,1.5,2;1.5,0,2")
f = tsr.features()[-1]
assert f["error"] == "", f
x, y = centre()
assert abs(x - 1.2) < 1e-4 and abs(y - 0.8) < 1e-4, (x, y)
assert abs(f["inputs"]["edgeDistance1"] - 1.2) < 1e-6 and abs(f["inputs"]["edgeDistance2"] - 0.8) < 1e-6, f["inputs"]

# One edge only: the hole slides square to it.
tsr.edit_feature(f["id"], edgeRefs="0,1.5,2", edgeDistance1=2.5, edgeDistance2=0.0)
x, y = centre()
assert abs(x - 2.5) < 1e-4 and abs(y - 0.8) < 1e-4, (x, y)

# A distance that puts the hole off the face is refused.
try:
    tsr.edit_feature(f["id"], edgeDistance1=9.0)
    raise SystemExit("a hole off the face was accepted")
except RuntimeError:
    pass
print("hole edge refs: OK")
