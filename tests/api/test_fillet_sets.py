# Fillet selection sets: edges in up to three sets, each with its own radius,
# rounded in one feature (as the familiar panel's +).
import math
import tsr

cmd = tsr.run_command


def vol():
    return tsr.mass_properties("Body1")["volume"]


def near(a, b, tol=1e-5):
    assert abs(a - b) < tol, (a, b)


cmd("tsr.primitive.box", length=4.0, width=3.0, height=2.0)
k = 1 - math.pi / 4
# Front top edge 2 mm, back top edge 5 mm, right bottom edge 3 mm.
cmd("tsr.feature.fillet", edges="2,0,2", radius=0.2, sets="3", edges2="2,3,2", radius2=0.5,
    edges3="4,1.5,0", radius3=0.3)
near(vol(), 24 - k * (0.04 * 4 + 0.25 * 4 + 0.09 * 3))
f = tsr.features()[-1]
assert "@" in f["inputs"]["edges2"], f["inputs"]       # signatures recorded for every set
# Fewer sets shown: the hidden ones are left out.
tsr.edit_feature(f["id"], sets="1")
near(vol(), 24 - k * 0.04 * 4)
tsr.edit_feature(f["id"], sets="2", radius2=0.4)
near(vol(), 24 - k * (0.04 * 4 + 0.16 * 4))
# The sets follow a box edit.
tsr.edit_feature(tsr.features()[0]["id"], length=5.0)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
near(vol(), 30 - k * (0.04 * 5 + 0.16 * 5))
print("fillet sets: OK")
