# Sheet metal Bend: a plate bent along a sketched line. The flat pattern stays
# the same (with the bend's line on it); walls on the moving side follow.
import json
import math
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-6):
    assert abs(a - b) < tol, (a, b)


def vol(n):
    return tsr.mass_properties(n)["volume"]


cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}], "constraints": []}))
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
# A line across the top at x = 30 mm: the last 10 mm bend down.
cmd("tsr.sketch.create", plane="XY", offset=0.1, data=json.dumps({
    "points": [[0, 0], [3, -1], [3, 4]], "entities": [{"type": "line", "p": [1, 2]}], "constraints": []}))
cmd("tsr.sheet.bend", body="Body1", sketch="Sketch2")
assert tsr.features()[-1]["error"] == ""
near(vol("Body1"), 1.2)                       # K = 0.5: nothing gained or lost
ba = math.pi / 2 * (0.1 + 0.5 * 0.1)
lo, hi = tsr.bounding_box("Body1")
near(hi[0], 3 - ba / 2 + 0.2)                 # the bend's outside
near(lo[2], -0.1 - (1 - ba / 2))              # the wall hangs below the bend
# Flat: the plate as it was, with the bend's line on it.
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(vol("Body2"), 1.2)
lo, hi = tsr.bounding_box("Body2")
near(hi[0], 4.0)
assert tsr.mass_properties("Body2")["faces"] == 7
# An edge flange on the bent wall's bottom edge: the flat grows past x = 40 mm.
cmd("tsr.sheet.edgeFlange", body="Body1", edges="%f,1.5,%f" % (3 - ba / 2 + 0.2, -0.1 - (1 - ba / 2)), height=0.5)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(tsr.bounding_box("Body3")[1][0], 4.0 + ba + 0.5)
near(vol("Body3"), vol("Body1"))
# The other side moves instead: the first 30 mm bend down, the rest stays.
f = [x for x in tsr.features() if x["command"] == "tsr.sheet.bend"][0]
tsr.edit_feature(f["id"], otherSide=True)
lo, hi = tsr.bounding_box("Body1")
# The edge flange keeps to the bent wall's bottom edge (found by its lasting
# name): it now hangs from the other side, turned out past the bend by its
# height and thickness.
near(lo[0], 3 + ba / 2 - 0.2 - 0.6)
assert all(x["error"] == "" and x["warning"] == "" for x in tsr.features()), tsr.features()
# A line off the sheet is explained.
tsr.new_document()
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
    "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}], "constraints": []}))
cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
cmd("tsr.sketch.create", plane="XY", offset=0.5, data=json.dumps({
    "points": [[0, 0], [3, -1], [3, 4]], "entities": [{"type": "line", "p": [1, 2]}], "constraints": []}))
try:
    cmd("tsr.sheet.bend", body="Body1", sketch="Sketch2")
    raise AssertionError("a line off the sheet was accepted")
except RuntimeError as e:
    assert "face of the sheet" in str(e), e
print("sheet bend: OK")

# Cuts across the bend: on the folded sheet they unroll into the flat
# pattern; cut flat (Unfold) they wrap round the bend on Refold.
def bent():
    tsr.new_document()
    cmd("tsr.sketch.create", plane="XY", data=json.dumps({
        "points": [[0, 0], [4, 0], [4, 3], [0, 3]],
        "entities": [{"type": "line", "p": [0, 1]}, {"type": "line", "p": [1, 2]},
                     {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 0]}], "constraints": []}))
    cmd("tsr.sheet.flange", thickness=0.1, bendRadius=0.1, kFactor=0.5)
    cmd("tsr.sketch.create", plane="XY", offset=0.1, data=json.dumps({
        "points": [[0, 0], [3, -1], [3, 4]], "entities": [{"type": "line", "p": [1, 2]}], "constraints": []}))
    cmd("tsr.sheet.bend", body="Body1", sketch="Sketch2")


bent()
cmd("tsr.primitive.box", length=0.8, width=0.4, height=1.0, x=2.7, y=1.0, z=-0.5, operation="Cut")
took = 1.2 - vol("Body1")
assert took > 0.02, took
cmd("tsr.sheet.flatPattern", body="Body1", placement="In Place")
near(vol("Body2"), 1.2 - took, 2e-4)

bent()
cmd("tsr.sheet.unfold", body="Body1")
slot = 0.4 * 1.0 * 0.1
cmd("tsr.primitive.box", length=1.0, width=0.4, height=1.0, x=2.5, y=1.0, z=-0.5, operation="Cut")
near(vol("Body1"), 1.2 - slot)
cmd("tsr.sheet.refold", body="Body1")
near(vol("Body1"), 1.2 - slot, 2e-4)
print("bend: cuts across it OK")
