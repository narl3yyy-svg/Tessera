# Projected sketch geometry follows its body edge: a sketch on the top of a
# box with the box's front edge projected (and a rectangle tied to it) keeps
# up when the box gets longer; a projected circle follows a hole's size.
import json
import math
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-6):
    assert abs(a - b) < tol, (a, b)


cmd("tsr.primitive.box", length=2.0, width=2.0, height=1.0)
data = {
    "points": [[0, 0], [0, 0], [2, 0], [2, 1], [0, 1]],
    "entities": [{"type": "line", "p": [1, 2], "projected": True, "source": "Body1|1,0,1"},
                 {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}],
    "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0}, {"type": "fix", "p": [2], "v": 2.0, "v2": 0.0},
                    {"type": "vertical", "e": [1]}, {"type": "vertical", "e": [3]},
                    {"type": "horizontal", "e": [2]}, {"type": "distance", "e": [3], "v": 1.0}]}
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(data))
cmd("tsr.feature.extrude", sketch="Sketch1", distance=0.5, operation="New Body")
near(tsr.mass_properties("Body2")["volume"], 2 * 1 * 0.5)
# The box 30 mm long: the projected edge, and the rectangle on it, follow.
tsr.edit_feature(tsr.features()[0]["id"], length=3.0)
near(tsr.mass_properties("Body2")["volume"], 3 * 1 * 0.5)
assert tsr.features()[-1]["error"] == ""

# A projected circle follows the hole it came from.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.primitive.cylinder", diameter=1.0, height=3.0, x=2.0, y=2.0, z=-1.0, operation="Cut")
data = {
    "points": [[0, 0], [2, 2]],
    "entities": [{"type": "circle", "c": 1, "r": 0.5, "projected": True, "source": "Body1|2.5,2,1"}],
    "constraints": [{"type": "fix", "p": [1], "v": 2.0, "v2": 2.0}, {"type": "radius", "e": [0], "v": 0.5}]}
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(data))
cmd("tsr.feature.extrude", sketch="Sketch1", distance=0.5, operation="New Body")
near(tsr.mass_properties("Body2")["volume"], math.pi * 0.25 * 0.5)
tsr.edit_feature(tsr.features()[1]["id"], diameter=2.0)
# Same point reference: the hole's top edge now passes through (3, 2, 1).
near(tsr.mass_properties("Body2")["volume"], math.pi * 1.0 * 0.5, 1e-5)
print("projection follow: OK")
