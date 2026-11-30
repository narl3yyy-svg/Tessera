import json
# Configurations: a table of design variants (parameter values and feature
# suppression per row); activating a row sets the design to it, undoably.
import tsr

cmd = tsr.run_command


def vol():
    return tsr.mass_properties("Body1")["volume"]


def near(a, b, tol=1e-6):
    assert abs(a - b) < tol, (a, b)


cmd("tsr.parameters.addUser", name="len", expression="40 mm", unit="mm", comment="")
cmd("tsr.primitive.box", length="len", width=2.0, height=1.0)
cmd("tsr.feature.fillet", edges="2,0,1", radius=0.2)
fillet = tsr.features()[-1]["id"]
near(vol(), 8 - (1 - 3.14159265358979 / 4) * 0.04 * 4, 1e-4)

tsr.set_configurations({
    "columns": [{"kind": "parameter", "target": "len"}, {"kind": "suppress", "target": str(fillet)}],
    "rows": [{"name": "Short", "values": ["20 mm", "Suppressed"]},
             {"name": "Long", "values": ["60 mm", "Unsuppressed"]}],
})
tsr.activate_configuration("Short")
near(vol(), 4.0)
assert tsr.configurations()["active"] == "Short"
tsr.activate_configuration("Long")
near(vol(), 12 - (1 - 3.14159265358979 / 4) * 0.04 * 6, 1e-4)
tsr.undo()                                   # back to Short in one step
near(vol(), 4.0)
assert tsr.configurations()["active"] == "Short"

for bad in ({"columns": [{"kind": "parameter", "target": "nope"}], "rows": []},
            {"columns": [], "rows": [{"name": "A", "values": []}, {"name": "A", "values": []}]}):
    try:
        tsr.set_configurations(bad)
        raise AssertionError("accepted %s" % bad)
    except RuntimeError:
        pass
try:
    tsr.activate_configuration("Missing")
    raise AssertionError("activated a missing row")
except RuntimeError:
    pass
# A material column: each configuration gives a body its material (its mass follows).
tsr.new_document()
tsr.run_command("tsr.primitive.box", length=1.0, width=1.0, height=1.0)
tsr.set_configurations({"columns": [{"kind": "material", "target": "Body1"}],
                        "rows": [{"name": "Alu", "values": ["Aluminum"]}, {"name": "Steel", "values": ["Steel"]}]})
tsr.activate_configuration("Alu")
assert tsr.mass_properties("Body1")["material"] == "Aluminum"
tsr.activate_configuration("Steel")
assert tsr.mass_properties("Body1")["material"] == "Steel"
tsr.undo()
assert tsr.mass_properties("Body1")["material"] == "Aluminum"
try:
    tsr.set_configurations({"columns": [{"kind": "material", "target": "Body1"}],
                            "rows": [{"name": "X", "values": ["Unobtainium"]}]})
    raise AssertionError("an unknown material was accepted")
except RuntimeError:
    pass
# An appearance column: each configuration paints the body.
tsr.set_configurations({"columns": [{"kind": "appearance", "target": "Body1"}],
                        "rows": [{"name": "Red", "values": ["#cc2020;glossy"]}, {"name": "Plain", "values": [""]}]})
tsr.activate_configuration("Red")
assert tsr.mass_properties("Body1")["color"] == "#cc2020;glossy", tsr.mass_properties("Body1")
tsr.activate_configuration("Plain")
assert tsr.mass_properties("Body1")["color"] == ""
try:
    tsr.set_configurations({"columns": [{"kind": "appearance", "target": "Body1"}],
                            "rows": [{"name": "X", "values": ["red"]}]})
    raise AssertionError("a bad appearance was accepted")
except RuntimeError as e:
    assert "appearance" in str(e), e
# A feature value column: the box's height per row (an expression), and a
# fillet's radius; no user parameter needed.
tsr.new_document()
tsr.run_command("tsr.primitive.box", length=1.0, width=1.0, height=1.0)
box = tsr.features()[-1]["id"]
tsr.set_configurations({"columns": [{"kind": "feature", "target": "%d:height" % box}],
                        "rows": [{"name": "Short", "values": ["10 mm"]}, {"name": "Tall", "values": ["2 * 15 mm"]}]})
tsr.activate_configuration("Tall")
assert abs(tsr.mass_properties("Body1")["volume"] - 3.0) < 1e-9, tsr.mass_properties("Body1")
tsr.activate_configuration("Short")
assert abs(tsr.mass_properties("Body1")["volume"] - 1.0) < 1e-9
for bad in ("%d:nothing" % box, "999:height"):
    try:
        tsr.set_configurations({"columns": [{"kind": "feature", "target": bad}], "rows": [{"name": "X", "values": ["1"]}]})
        raise AssertionError("accepted " + bad)
    except RuntimeError:
        pass
# A sketch dimension column: the profile's width per row.
tsr.new_document()
rect = {"points": [[0, 0], [0, 0], [4, 0], [4, 3], [0, 3]],
        "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                     {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}],
        "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0},
                        {"type": "horizontal", "e": [0]}, {"type": "vertical", "e": [1]},
                        {"type": "horizontal", "e": [2]}, {"type": "vertical", "e": [3]},
                        {"type": "distance", "e": [0], "v": 4.0, "name": "d1"},
                        {"type": "distance", "e": [1], "v": 3.0, "name": "d2"}]}
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(rect))
sk = tsr.features()[-1]["id"]
tsr.run_command("tsr.feature.extrude", distance=1.0)
assert abs(tsr.mass_properties("Body1")["volume"] - 12) < 1e-9
tsr.set_configurations({"columns": [{"kind": "dimension", "target": "%d:d1" % sk}],
                        "rows": [{"name": "Wide", "values": ["60 mm"]}, {"name": "Narrow", "values": ["20 mm"]}]})
tsr.activate_configuration("Wide")
assert abs(tsr.mass_properties("Body1")["volume"] - 18) < 1e-9, tsr.mass_properties("Body1")
tsr.activate_configuration("Narrow")
assert abs(tsr.mass_properties("Body1")["volume"] - 6) < 1e-9
try:
    tsr.set_configurations({"columns": [{"kind": "dimension", "target": "%d:d9" % sk}], "rows": []})
    raise AssertionError("accepted a missing dimension")
except RuntimeError as e:
    assert "d9" in str(e), e
# Export every configuration (one file each); the design is left as it was.
import os, tempfile
tsr.new_document()
tsr.run_command("tsr.primitive.box", length=1.0, width=1.0, height=1.0)
box = tsr.features()[-1]["id"]
tsr.set_configurations({"columns": [{"kind": "feature", "target": "%d:height" % box}],
                        "rows": [{"name": "Short", "values": ["10 mm"]}, {"name": "Tall", "values": ["30 mm"]}]})
before = tsr.mass_properties("Body1")["volume"]
out = tempfile.mkdtemp()
files = tsr.export_configurations(out, ".stl")
assert [os.path.basename(f) for f in files] == ["Design_Short.stl", "Design_Tall.stl"], files
sizes = [os.path.getsize(f) for f in files]
assert all(s > 0 for s in sizes), sizes
assert abs(tsr.mass_properties("Body1")["volume"] - before) < 1e-9
try:
    tsr.new_document()
    tsr.export_configurations(out, ".step")
    raise AssertionError("exported a design with no configurations")
except RuntimeError as e:
    assert "no configurations" in str(e), e
print("configurations: OK")
