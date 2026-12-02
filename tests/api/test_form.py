# Create Form: a plane form (a flat sheet until its control points move), a
# control point lifted through the kept grid (what Edit Form does), and a
# cylinder form with a thickness: a solid tube.
import json
import tsr

cmd = tsr.run_command
cmd("tsr.form.create", shape="Plane", width=4.0, depth=4.0, facesU=4, facesV=4)
f = tsr.features()[-1]
assert f["error"] == "", f
lo, hi = tsr.bounding_box("Body1")
assert abs(hi[0] - lo[0] - 4) < 1e-6 and abs(hi[1] - lo[1] - 4) < 1e-6 and abs(hi[2] - lo[2]) < 1e-6, (lo, hi)
assert abs(tsr.mass_properties("Body1")["area"] - 16) < 1e-6

# Lift the middle row of control points 1 cm: the sheet bulges, smoothly.
rows, cols = 5, 5
net = []
for r in range(rows):
    for c in range(cols):
        net.append([4 * (c / (cols - 1) - 0.5), 4 * (r / (rows - 1) - 0.5), 1.0 if r == 2 else 0.0])
tsr.edit_feature(f["id"], net=json.dumps(net))
assert tsr.features()[-1]["error"] == ""
lo, hi = tsr.bounding_box("Body1")
assert 0.3 < hi[2] < 1.0 and abs(lo[2]) < 1e-6, (lo, hi)       # the surface rises, below its control points
assert tsr.mass_properties("Body1")["area"] > 16.1

# A cylinder form 3 mm thick: a solid tube.
cmd("tsr.form.create", shape="Cylinder", diameter=2.0, height=3.0, facesU=8, facesV=3, thickness=0.3)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
v = tsr.mass_properties("Body2")["volume"]
lo, hi = tsr.bounding_box("Body2")
assert v > 0 and abs(hi[2] - lo[2] - 3.0) < 1e-6, (v, lo, hi)
# On a plane: the form stands on XZ, so it rises along -Y (that plane's normal).
cmd("tsr.form.create", shape="Plane", plane="XZ", width=2.0, depth=2.0)
lo, hi = tsr.bounding_box("Body3")
assert abs(hi[1] - lo[1]) < 1e-6 and abs(hi[0] - lo[0] - 2) < 1e-6, (lo, hi)

# A sphere form: a closed solid, near a ball of its diameter (the B-spline sits
# inside its control points, so a little smaller).
cmd("tsr.form.create", shape="Sphere", diameter=4.0, facesU=8, facesV=4)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
v = tsr.mass_properties("Body4")["volume"]
ball = 4.0 / 3.0 * 3.141592653589793 * 8
assert 0.3 * ball < v < ball, (v, ball)
lo, hi = tsr.bounding_box("Body4")
assert abs(lo[2]) < 1e-3 and 2.0 < hi[2] <= 4.0 + 1e-6, (lo, hi)
# A box form: closed too, within its box.
cmd("tsr.form.create", shape="Box", width=3.0, depth=2.0, height=2.0, facesU=8, facesV=2)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
v = tsr.mass_properties("Body5")["volume"]
assert 0.2 * 12 < v < 12, v
print("form: OK")
