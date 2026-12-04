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

# A projected edge that is neither straight nor a circle (an elliptical
# cylinder's top edge) is kept as a spline through points along it: those
# points follow the edge too. The copy starts on the wrong size on purpose.
tsr.new_document()
ell = {"points": [[0, 0], [0, 0], [3, 0]],
       "entities": [{"type": "ellipse", "c": 1, "p": [2, -1], "r": 2.0}],
       "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0}, {"type": "fix", "p": [2], "v": 3.0, "v2": 0.0},
                       {"type": "radius", "e": [0], "v": 2.0, "name": "d1"}]}
cmd("tsr.sketch.create", plane="XY", data=json.dumps(ell))
cmd("tsr.feature.extrude", distance=1.0)
n = 32
pts = [[0, 0]] + [[math.cos(2 * math.pi * k / n), 0.5 * math.sin(2 * math.pi * k / n)] for k in range(n)]
fit = list(range(1, n + 1)) + [1]
copy = {"points": pts,
        "entities": [{"type": "spline", "fit": fit, "projected": True, "source": "Body1|0,2,1"}],
        "constraints": [{"type": "fix", "p": [k], "v": pts[k][0], "v2": pts[k][1]} for k in range(1, n + 1)]}
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(copy))
cmd("tsr.feature.extrude", sketch="Sketch2", distance=0.5, operation="New Body")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
# (a spline through 32 points: within 1 % of the ellipse's area)
near(tsr.mass_properties("Body2")["volume"], math.pi * 3 * 2 * 0.5, 0.1)        # laid onto the edge as it is
# The same edge projected as an ellipse (what Project makes now): exact.
exact = {"points": [[0, 0], [0, 0], [1, 0]],
         "entities": [{"type": "ellipse", "c": 1, "p": [2, -1], "r": 0.5, "projected": True, "source": "Body1|0,2,1"}],
         "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0}, {"type": "fix", "p": [2], "v": 1.0, "v2": 0.0},
                         {"type": "radius", "e": [0], "v": 0.5}]}
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(exact))
cmd("tsr.feature.extrude", sketch="Sketch3", distance=0.5, operation="New Body")
near(tsr.mass_properties("Body3")["volume"], math.pi * 3 * 2 * 0.5)
tsr.set_sketch_dimension("d1", "15 mm")
near(tsr.mass_properties("Body2")["volume"], math.pi * 3 * 1.5 * 0.5, 0.1)      # the spline follows
near(tsr.mass_properties("Body3")["volume"], math.pi * 3 * 1.5 * 0.5)           # the ellipse follows exactly
tsr.set_sketch_dimension("d1", "40 mm")                                          # now the long axis is the other one
near(tsr.mass_properties("Body3")["volume"], math.pi * 3 * 4 * 0.5)

# A circle seen at a tilt is an ellipse: a cylinder's rim seen from a plane
# turned 60 degrees about X shows half its width one way.
tsr.new_document()
cmd("tsr.primitive.cylinder", diameter=2.0, height=1.0)
el = tsr.sketch_projected_ellipse("Body1", [1, 0, 1], "custom:0,0,0,0,%r,%r,1,0,0" % (-math.sin(math.radians(60)), math.cos(math.radians(60))))
near(math.hypot(el["ax"] - el["cx"], el["ay"] - el["cy"]), 1.0)
near(el["minor"], 0.5)
assert el["full"]

# Include 3D Geometry: included edges remember their body edge and follow it
# in space (the box made taller: the top edges rise).
tsr.new_document()
cmd("tsr.primitive.box", length=2.0, width=2.0, height=1.0)
data = tsr.sketch_include(json.dumps({"points": [[0, 0]], "entities": [], "constraints": []}), "XY", "Body1")
inc = json.loads(data)
assert all(e.get("source", "").startswith("Body1|") for e in inc["entities"]), inc["entities"]
assert max(p[2] if len(p) > 2 else 0 for p in inc["points"]) == 1.0
cmd("tsr.sketch.create", plane="XY", data=data)
name = tsr.features()[-1]["name"]
tsr.edit_feature(tsr.features()[0]["id"], height=3.0, length=4.0)
after = json.loads(tsr.sketch_data(name))
near(max(p[2] if len(p) > 2 else 0 for p in after["points"]), 3.0)
near(max(p[0] for p in after["points"]), 4.0)
assert len(after["entities"]) == 12, after["entities"]
# Intersect curves ("Body1|section": where the body crosses the sketch plane)
# follow the body: a box cut at mid height, then made longer and wider.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=2.0, height=3.0)
data = {
    "points": [[0, 0], [0, 0], [4, 0], [4, 2], [0, 2]],
    "entities": [{"type": "line", "p": [a, b], "projected": True, "source": "Body1|section"}
                 for a, b in ((1, 2), (2, 3), (3, 4), (4, 1))],
    "constraints": [{"type": "fix", "p": [k], "v": float(x), "v2": float(y)}
                    for k, x, y in ((1, 0, 0), (2, 4, 0), (3, 4, 2), (4, 0, 2))]}
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(data))
cmd("tsr.feature.extrude", sketch="Sketch1", distance=0.5, operation="New Body")
near(tsr.mass_properties("Body2")["volume"], 4 * 2 * 0.5)
tsr.edit_feature(tsr.features()[0]["id"], length=6.0, width=2.5)
assert tsr.features()[-1]["error"] == "" and tsr.features()[1]["error"] == "", tsr.features()
P = json.loads(tsr.sketch_data("Sketch1"))["points"]
assert sorted(map(tuple, P[1:])) == [(0, 0), (0, 2.5), (6, 0), (6, 2.5)], P
near(tsr.mass_properties("Body2")["volume"], 6 * 2.5 * 0.5)

# A cylinder's section is a circle that follows its diameter.
tsr.new_document()
cmd("tsr.primitive.cylinder", diameter=2.0, height=3.0)
sec = json.loads(tsr.sketch_section("Body1", "XY", 1.0))
kinds = sorted(e["type"] for e in sec["entities"])
assert kinds in (["circle"], ["arc", "arc"]), sec["entities"]
assert all(e["projected"] and e["source"] == "Body1|section" for e in sec["entities"]), sec["entities"]
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(sec))
tsr.edit_feature(tsr.features()[0]["id"], diameter=3.0)
assert tsr.features()[-1]["error"] == "", tsr.features()
after = json.loads(tsr.sketch_data("Sketch1"))
for e in after["entities"]:
    near(e["r"], 1.5)
    for k in e.get("p", []):
        near(math.hypot(after["points"][k][0] - after["points"][e["c"]][0],
                        after["points"][k][1] - after["points"][e["c"]][1]), 1.5)

print("projection follow: OK")
