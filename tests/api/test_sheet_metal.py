# SHEET METAL tab: Flange makes a sheet from a profile (thickness, bend
# radius, K-factor), Edge Flange bends walls up from its edges (also from a
# flange's own edges), Flat Pattern lays it flat.
import json
import math
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-4):
    assert abs(a - b) < tol, (a, b)


def vol(n):
    return tsr.mass_properties(n)["volume"]


cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}],
    "constraints": []}))
# 1 mm sheet, 1 mm bends, neutral layer in the middle (K = 0.5).
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
assert tsr.mass_properties("Body1")["sheet"]
near(vol("Body1"), 1.2)

# A 10 mm wall bent down from the front top edge.
cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,0,0.1", height=1.0)
bend = math.pi / 4 * (0.2 ** 2 - 0.1 ** 2) * 4
near(vol("Body1"), 1.2 + bend + 0.4)
lo, hi = tsr.bounding_box("Body1")
near(lo[1], -0.2)
near(lo[2], -1.1)

# A 5 mm return flange from the wall's bottom edge (outer face): bends under the sheet.
cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,-0.2,-1.1", height=0.5)
folded = 1.2 + 2 * bend + 0.4 + 0.2
near(vol("Body1"), folded)

# Flat: each bend becomes its neutral length (quarter turn of 1.5 mm radius).
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
ba = math.pi / 2 * 0.15
near(vol("Body2"), 1.2 + 0.4 * (ba + 1.0) + 0.4 * (ba + 0.5))
near(vol("Body2"), folded)   # K = 0.5: no material is gained or lost
lo, hi = tsr.bounding_box("Body2")
near(lo[1], -(2 * ba + 1.5))
near(lo[2], 0.0)
near(hi[2], 0.1)

# Bend lines: each bend's centre line is drawn on the flat, splitting one face;
# the solid is the same.
f = tsr.features()[-1]
with_lines = tsr.mass_properties("Body2")["faces"]
tsr.edit_feature(f["id"], bendLines=False)
assert tsr.mass_properties("Body2")["faces"] == with_lines - 2, with_lines
near(vol("Body2"), folded)
tsr.edit_feature(f["id"], bendLines=True)

# Beside: clear of the folded body along X.
f = tsr.features()[-1]
tsr.edit_feature(f["id"], placement="Beside")
lo2, hi2 = tsr.bounding_box("Body2")
near(lo2[0], tsr.bounding_box("Body1")[1][0] + 1.0)

# A taller first flange: everything after follows.
first = [x for x in tsr.features() if x["command"] == "tsr.sheet.edgeFlange"][0]
tsr.edit_feature(first["id"], height=2.0)
assert all(x["error"] == "" for x in tsr.features()), tsr.features()
near(vol("Body1"), folded + 0.4)

# Edge Flange refuses an ordinary body.
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=20.0)
try:
    cmd("tsr.sheet.edgeFlange", body="Body3", edges="20.5,0,1", height=1.0)
    raise AssertionError("flange on a plain box accepted")
except RuntimeError as e:
    assert "sheet metal" in str(e), e

# Holes cut after the flanges show in the flat: one through the base, one
# through the wall (laid flat with it).
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}],
    "constraints": []}))
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,0,0.1", height=1.0)
cmd("tsr.primitive.cylinder", diameter=0.5, height=1.0, x=2.0, y=1.5, z=-0.5, operation="Cut", target="Body1")
cmd("tsr.sketch.create", plane="XZ", data=json.dumps({
    "points": [[0, 0], [2, -0.6]], "entities": [{"type": "circle", "c": 1, "r": 0.2}], "constraints": []}))
cmd("tsr.feature.extrude", sketch="Sketch2", direction="Symmetric", distance=1.0, operation="Cut", target="Body1")
holed = vol("Body1")
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(vol("Body2"), holed)   # K = 0.5: the flat has the same volume, holes and all
assert tsr.mass_properties("Body2")["faces"] == 6 + 2 + 1, tsr.mass_properties("Body2")

# Width Offsets: a flange 20 mm wide, 10 mm in from each end of the 40 mm edge.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}],
    "constraints": []}))
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,0,0.1", height=1.0, width="Offsets", offset1=1.0, offset2=1.0)
near(vol("Body1"), 1.2 + math.pi / 4 * (0.2 ** 2 - 0.1 ** 2) * 2 + 0.1 * 1.0 * 2)
lo, hi = tsr.bounding_box("Body1")
near(lo[0], 0.0)   # the plate still runs the full 40 mm
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(vol("Body2"), 1.2 + 0.1 * (math.pi / 2 * 0.15 + 1.0) * 2)
try:
    tsr.edit_feature(tsr.features()[2]["id"], offset1=2.5, offset2=2.0)   # nothing left
    raise AssertionError("offsets longer than the edge accepted")
except RuntimeError:
    pass
print("sheet metal: OK")

# Corner relief: two flanges meeting at a corner; Round / Square cut through
# the corner (bends and base, not the walls), folded and flat alike.
def corner(relief, size=0.0, flat=True):
    tsr.new_document()
    cmd("tsr.sketch.create", plane="XY", data=json.dumps({
        "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
        "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                     {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}],
        "constraints": []}))
    cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
    cmd("tsr.sheet.edgeFlange", body="Body1", edges="2,0,0.1;0,1.5,0.1", height=1.0,
        cornerRelief=relief, reliefSize=size)
    folded = vol("Body1")
    if not flat:
        return folded
    cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
    assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
    return folded, vol("Body2")


plain = corner("None")
rnd = corner("Round")                     # 4 mm across: 2 x (radius + thickness)
sq = corner("Square")
quarter_r = math.pi * 0.2 ** 2 / 4 * 0.1   # the base's corner, round
quarter_s = 0.2 * 0.2 * 0.1
near(plain[1] - rnd[1], 3 * quarter_r)     # flat: base corner and both strips' ends
near(plain[1] - sq[1], 3 * quarter_s)
assert plain[0] - rnd[0] > quarter_r, (plain, rnd)   # folded: the corner and both bends there
assert plain[0] - sq[0] > plain[0] - rnd[0]
small = corner("Round", 0.2)              # a 2 mm relief
near(plain[1] - small[1], 3 * math.pi * 0.1 ** 2 / 4 * 0.1)

# Corner Close: the second flange carried on past the corner by bend radius and
# thickness, so the corner is shut; the flat strips do not overlap.
closed = corner("Close")
# Folded: the later flange's section 2 mm on, and the earlier one's 1 mm on
# (where they overlap, in the bends, counted once).
assert closed[0] - plain[0] > 0.2 * (math.pi / 4 * (0.2 ** 2 - 0.1 ** 2) + 0.1 * 1.0) + 0.1 * 0.1 * 0.9, (closed, plain)
assert closed[0] - plain[0] < 0.2 * (math.pi / 4 * (0.2 ** 2 - 0.1 ** 2) + 0.1 * 1.0) + 0.1 * (math.pi / 4 * (0.2 ** 2 - 0.1 ** 2) + 0.1 * 1.0)
# The walls meet: a probe in the old gap (between the earlier wall's end and
# the later wall, at wall height) takes nothing out of the plain corner, and
# something out of the closed one.
def probe():
    before = vol("Body1")
    cmd("tsr.primitive.box", length=0.06, width=0.06, height=0.2, x=-0.08, y=-0.18, z=-0.6, operation="Cut")
    took = before - vol("Body1")
    tsr.undo()
    return took
corner("None", flat=False); assert probe() < 1e-9
corner("Close", flat=False); assert probe() > 1e-4
assert closed[1] > plain[1]
# Miter: closed, then a 1 mm gap along the corner's diagonal.
mit = corner("Miter")
assert plain[0] < mit[0] < closed[0], (plain, mit, closed)
assert mit[1] < closed[1]
corner("Miter", flat=False); assert probe() > 1e-4      # off the diagonal: still closed
m = tsr.mass_properties("Body1")
assert m["solids"] == 1, m
def probe_diag():   # on the corner's diagonal, where the walls cross
    before = vol("Body1")
    cmd("tsr.primitive.box", length=0.02, width=0.02, height=0.2, x=-0.16, y=-0.16, z=-0.6, operation="Cut")
    took = before - vol("Body1")
    tsr.undo()
    return took
assert probe_diag() < 1e-9                     # Miter: the gap
corner("Close", flat=False); assert probe_diag() > 1e-6
print("corner close / miter: OK")
