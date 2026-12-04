# Combine with New Component: the result is a new body in a component of its
# own; the target stays, the tools go unless Keep Tools is on.
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                  # Body1
cmd("tsr.primitive.box", length=1.0, width=1.0, height=3.0, x=1.0, y=1.0)    # Body2, overlaps Body1 by 1
cmd("tsr.feature.combine", target="Body1", tools="Body2", operation="Join", newComponent=True)
f = tsr.features()[-1]
assert f["error"] == "", f
comps = {c["name"]: c["bodies"] for c in tsr.components()}
assert comps == {"Component1": ["Body3"]}, comps
assert abs(tsr.mass_properties("Body3")["volume"] - 18.0) < 1e-9, tsr.mass_properties("Body3")
assert abs(tsr.mass_properties("Body1")["volume"] - 16.0) < 1e-9          # the target is as it was
try:
    tsr.mass_properties("Body2")
    raise SystemExit("the tool body should be consumed")
except SystemExit:
    raise
except Exception:
    pass

# Keep Tools: the tool stays too; Cut gives the plate with a pocket.
tsr.edit_feature(f["id"], operation="Cut", keep=True)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert abs(tsr.mass_properties("Body2")["volume"] - 3.0) < 1e-9
vols = sorted(round(tsr.mass_properties(b)["volume"], 6) for c in tsr.components() for b in c["bodies"])
assert vols == [15.0], vols

# Replayed after an earlier edit: one component still, following the change.
tsr.edit_feature(tsr.features()[0]["id"], height=2.0)
assert all(x["error"] == "" for x in tsr.features()), tsr.features()
comps = tsr.components()
assert len(comps) == 1 and len(comps[0]["bodies"]) == 1, comps
assert abs(tsr.mass_properties(comps[0]["bodies"][0])["volume"] - 30.0) < 1e-9

# Off again: the target itself is changed, and the component goes.
tsr.edit_feature(f["id"], newComponent=False)
assert tsr.components() == [], tsr.components()
assert abs(tsr.mass_properties("Body1")["volume"] - 30.0) < 1e-9

# An edit naming a body that never existed is still refused, with the reason.
try:
    tsr.edit_feature(f["id"], tools="Nope")
    raise SystemExit("should have failed")
except SystemExit:
    raise
except Exception as e:
    assert "does not exist" in str(e), e
assert all(x["error"] == "" for x in tsr.features()), tsr.features()
print("ok")
