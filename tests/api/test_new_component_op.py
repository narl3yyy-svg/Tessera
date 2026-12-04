# Operation: New Component, as in the familiar Extrude / Revolve / primitive
# panels: the new body is put in a component of its own.
import json
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=2.0, width=2.0, height=1.0)
assert tsr.components() == [], tsr.components()

# A primitive as a new component.
cmd("tsr.primitive.cylinder", diameter=1.0, height=2.0, x=5.0, operation="New Component")
comps = {c["name"]: c["bodies"] for c in tsr.components()}
assert comps == {"Component1": ["Body2"]}, comps

# An extruded sketch as a new component.
sk = {"points": [[0, 0], [8, 0], [9, 0], [9, 1], [8, 1]],
      "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                   {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}], "constraints": []}
cmd("tsr.sketch.create", plane="XY", data=json.dumps(sk))
cmd("tsr.feature.extrude", sketch=tsr.features()[-1]["name"], distance=1.0, operation="New Component")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]["error"]
comps = {c["name"]: c["bodies"] for c in tsr.components()}
assert comps == {"Component1": ["Body2"], "Component2": ["Body3"]}, comps
assert abs(tsr.mass_properties("Body3")["volume"] - 1.0) < 1e-9

# Replayed after an earlier edit: the same components, once each.
tsr.edit_feature(tsr.features()[0]["id"], height=2.0)
comps = {c["name"]: c["bodies"] for c in tsr.components()}
assert comps == {"Component1": ["Body2"], "Component2": ["Body3"]}, comps
assert all(f["error"] == "" for f in tsr.features()), tsr.features()

# Changed back to New Body: its component goes.
tsr.edit_feature(tsr.features()[-1]["id"], operation="New Body")
comps = {c["name"]: c["bodies"] for c in tsr.components()}
assert comps == {"Component1": ["Body2"]}, comps
tsr.undo()
assert len(tsr.components()) == 2

# With a component active, the New Component body is its own component's
# only, not the active one's as well.
tsr.activate_component("Component1")
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=12.0, operation="New Component")
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=14.0)
tsr.activate_component("")
comps = {c["name"]: c["bodies"] for c in tsr.components()}
assert comps == {"Component1": ["Body2", "Body5"], "Component2": ["Body3"], "Component3": ["Body4"]}, comps
tsr.edit_feature(tsr.features()[0]["id"], height=1.5)          # and the same after a replay
assert {c["name"]: c["bodies"] for c in tsr.components()} == comps, tsr.components()
print("new component operation: OK")
