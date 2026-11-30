# Unfold / Refold: a sheet laid flat in the timeline, holes cut while flat,
# then folded back - each hole goes with the wall it was cut in.
import json
import math
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-5):
    assert abs(a - b) < tol, (a, b)


def vol(n="Body1"):
    return tsr.mass_properties(n)["volume"]


cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}],
    "constraints": []}))
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,0,0.1", height=1.0)   # a wall down from the front edge
folded = vol()
lo_f, hi_f = tsr.bounding_box("Body1")

cmd("tsr.sheet.unfold", body="Body1")
lo, hi = tsr.bounding_box("Body1")
near(lo[2], 0.0); near(hi[2], 0.1)                     # flat, where the base is
near(vol(), folded)                                     # K = 0.5: the same material
# Folding commands wait for Refold.
try:
    cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,3,0.1", height=1.0)
    raise AssertionError("flanged an unfolded sheet")
except RuntimeError as e:
    assert "Refold" in str(e), e

# Holes while flat: one in the base, one in the flange's wall (past its bend).
bend = math.pi / 2 * 0.15
hole = math.pi * 0.15 ** 2 * 0.1
cmd("tsr.primitive.cylinder", diameter=0.3, height=2.0, x=2.0, y=1.5, z=-1.0, operation="Cut")
cmd("tsr.primitive.cylinder", diameter=0.3, height=2.0, x=2.0, y=-(bend + 0.6), z=-1.0, operation="Cut")
near(vol(), folded - 2 * hole)

cmd("tsr.sheet.refold", body="Body1")
lo, hi = tsr.bounding_box("Body1")
near(lo[2], lo_f[2]); near(lo[1], lo_f[1])            # folded again
near(vol(), folded - 2 * hole)
# The wall's hole is in the wall, 6 mm down its straight part: a small cut
# through the wall there takes nothing; the same cut beside it does.
z_hole = -0.1 - 0.6
before = vol()
for x, empty in ((2.0, True), (3.0, False)):
    cmd("tsr.primitive.box", length=0.1, width=0.4, height=0.1, x=x - 0.05, y=-0.35, z=z_hole - 0.05, operation="Cut")
    took = before - vol()
    assert (took < 1e-9) == empty, (x, took)
    tsr.undo()
near(vol(), before)
# The flat pattern afterwards shows both holes again.
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(vol("Body2"), folded - 2 * hole)
try:
    cmd("tsr.sheet.refold", body="Body1")
    raise AssertionError("refolded a folded sheet")
except RuntimeError as e:
    assert "not unfolded" in str(e), e
print("sheet unfold: OK")

# A slot cut flat right across the bend (base, bend and wall): refolded, it
# wraps round the bend - the material in the bend goes too, not just the walls'.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}],
    "constraints": []}))
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,0,0.1", height=1.0)
folded = vol()
cmd("tsr.sheet.unfold", body="Body1")
slot = 0.4 * (bend + 0.6 + 0.3) * 0.1
cmd("tsr.primitive.box", length=0.4, width=bend + 0.9, height=1.0, x=1.0, y=-(bend + 0.6), z=-0.5, operation="Cut")
near(vol(), folded - slot)
cmd("tsr.sheet.refold", body="Body1")
near(vol(), folded - slot, 2e-4)
# Nothing left in the bend where the slot crossed it; beside it, the bend is whole.
before = vol()
for x, empty in ((1.2, True), (2.5, False)):
    cmd("tsr.primitive.box", length=0.1, width=0.1, height=0.1, x=x - 0.05, y=-0.13, z=-0.03, operation="Cut")
    took = before - vol()
    assert (took < 1e-5) == empty, (x, took)   # slabs: a sliver at most
    tsr.undo()
print("refold across a bend: OK")

# The other way: a slot cut across the bend of the folded sheet shows in the
# flat pattern (and on Unfold), the bend's share unrolled with it.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}],
    "constraints": []}))
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,0,0.1", height=1.0)
folded = vol()
cmd("tsr.primitive.box", length=0.4, width=0.6, height=0.6, x=1.0, y=-0.3, z=-0.3, operation="Cut")
took = folded - vol()
assert took > 0.02, took
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(vol("Body2"), folded - took, 2e-4)
tsr.undo()
cmd("tsr.sheet.unfold", body="Body1")
near(vol(), folded - took, 2e-4)
print("flat across a bend: OK")
