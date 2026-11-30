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
print("configurations: OK")
