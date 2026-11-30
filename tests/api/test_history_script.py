# Design history as a script: run in an empty design it builds the same design.
import json
import tsr

cmd = tsr.run_command
cmd("tsr.parameters.addUser", name="w", expression="30 mm", unit="mm", comment="width")
cmd("tsr.sketch.create", plane="XY", data=json.dumps({
    "points": [[0, 0], [0, 0], [3, 0], [3, 2], [0, 2]],
    "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                 {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}], "constraints": []}))
cmd("tsr.feature.extrude", sketch="Sketch1", distance="w / 3")
cmd("tsr.feature.fillet", edges="0,0,0.5", radius=0.2)
cmd("tsr.primitive.cylinder", diameter=0.5, height=3.0, x=1.5, y=1.0, z=-1.0, operation="Cut")
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=10.0)
tsr.suppress_feature(tsr.features()[-1]["id"], True)
before = tsr.mass_properties("Body1")
names = [f["name"] for f in tsr.features()]
script = tsr.history_script()
assert "tsr.parameters.addUser" in script and "tsr.feature.fillet" in script, script

tsr.new_document()
exec(script, {})
after = tsr.mass_properties("Body1")
assert abs(after["volume"] - before["volume"]) < 1e-9, (after, before)
assert [f["name"] for f in tsr.features()] == names, tsr.features()
assert tsr.features()[-1]["suppressed"]
# Still parametric: the parameter drives the extrude.
tsr.set_parameter("w", "60 mm")
assert abs(tsr.bounding_box("Body1")[1][2] - 2.0) < 1e-9, tsr.bounding_box("Body1")
print("history script: OK")
