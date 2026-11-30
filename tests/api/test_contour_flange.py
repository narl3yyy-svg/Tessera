# Contour Flange: a sheet bent along an open profile of lines (here an L);
# its flat pattern unrolls each bend on the neutral layer.
import json
import math
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-6):
    assert abs(a - b) < tol, (a, b)


def L_profile():
    cmd("tsr.sketch.create", plane="XY", data=json.dumps({
        "points": [[0, 0], [4, 0], [4, 3]],
        "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]}], "constraints": []}))


# 40 mm along X, turning left, 30 mm along Y; 1 mm sheet, 1 mm bend, 20 mm deep.
L_profile()
cmd("tsr.sheet.contourFlange", distance=2.0, thickness=0.1, bendRadius=0.1, kFactor=0.5)
m = tsr.mass_properties("Body1")
assert m["sheet"] and m["solids"] == 1, m
# Material on the inside of the turn: the profile is the outer face (bend 2 mm outside).
section = 0.1 * (3.8 + 2.8) + math.pi / 4 * (0.2 ** 2 - 0.1 ** 2)
near(m["volume"], section * 2.0)
lo, hi = tsr.bounding_box("Body1")
near(lo[0], 0.0); near(hi[0], 4.0); near(lo[1], 0.0); near(hi[1], 3.0); near(hi[2], 2.0)

# Flat: 38 + 28 mm straight plus the bend on the neutral layer (K = 0.5: same volume).
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
ba = math.pi / 2 * (0.1 + 0.5 * 0.1)
near(tsr.mass_properties("Body2")["volume"], (3.8 + 2.8 + ba) * 0.1 * 2.0)
near(tsr.mass_properties("Body2")["volume"], m["volume"])
lo, hi = tsr.bounding_box("Body2")
near(hi[0] - lo[0], 3.8 + 2.8 + ba)
near(hi[1] - lo[1], 0.1)

# Symmetric: half the depth each side of the sketch; the flat is the same size.
f = [x for x in tsr.features() if x["command"] == "tsr.sheet.contourFlange"][0]
tsr.edit_feature(f["id"], extent="Symmetric")
lo, hi = tsr.bounding_box("Body1")
near(lo[2], -1.0); near(hi[2], 1.0)
near(tsr.mass_properties("Body1")["volume"], m["volume"])
near(tsr.mass_properties("Body2")["volume"], m["volume"])
tsr.edit_feature(f["id"], extent="One Side")

# Side 2: the material outside the turn (the profile is the inner face).
tsr.new_document()
L_profile()
cmd("tsr.sheet.contourFlange", distance=2.0, thickness=0.1, bendRadius=0.1, kFactor=0.5, side="Side 2")
section = 0.1 * (3.9 + 2.9) + math.pi / 4 * (0.2 ** 2 - 0.1 ** 2)
near(tsr.mass_properties("Body1")["volume"], section * 2.0)
lo, hi = tsr.bounding_box("Body1")
near(lo[1], -0.1); near(hi[0], 4.1)

# An edge flange on the contour flange's end edge follows its wall.
cmd("tsr.sheet.edgeFlange", body="Body1", edges="4.1,3,1", height=1.0)   # the end wall's outer edge
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
assert tsr.mass_properties("Body2")["volume"] > section * 2.0

# A closed profile is refused (Flange is for those).
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 0]}],
    "constraints": []}))
try:
    cmd("tsr.sheet.contourFlange", distance=2.0)
    raise AssertionError("a closed profile was accepted")
except RuntimeError as e:
    assert "closed" in str(e), e
print("contour flange: OK")

# A cut across the bend unrolls into the flat; one made flat wraps round it.
def vol(n="Body1"):
    return tsr.mass_properties(n)["volume"]


tsr.new_document()
L_profile()
cmd("tsr.sheet.contourFlange", distance=2.0, thickness=0.1, bendRadius=0.1, kFactor=0.5)
full = vol()
cmd("tsr.primitive.box", length=1.0, width=1.0, height=0.4, x=3.5, y=-0.5, z=0.8, operation="Cut")
took = full - vol()
assert took > 0.02, took
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(vol("Body2"), full - took, 2e-4)
tsr.undo()
cmd("tsr.sheet.unfold", body="Body1")
near(vol(), full - took, 2e-4)
lo, hi = tsr.bounding_box("Body1")
tsr.undo()
tsr.undo()   # the cut too: cut it flat instead
cmd("tsr.sheet.unfold", body="Body1")
lo, hi = tsr.bounding_box("Body1")
slot = 1.0 * 0.4 * 0.1
cmd("tsr.primitive.box", length=1.0, width=2.0, height=0.4, x=3.3, y=lo[1] - 0.5, z=0.8, operation="Cut")
near(vol(), full - slot)
cmd("tsr.sheet.refold", body="Body1")
near(vol(), full - slot, 2e-4)
print("contour flange: cuts across the bend OK")
