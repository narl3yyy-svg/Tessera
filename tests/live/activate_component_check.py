import tsr
assert tsr.active_component() == "Arm", tsr.active_component()
comps = {c["name"]: c["bodies"] for c in tsr.components()}
new = tsr.features()[-1]
assert new["command"] == "tsr.primitive.box" and new["component"] == "Arm" and new["error"] == "", new
assert len(comps["Arm"]) == 2 and comps["Base"] == ["Body1"], comps
i = new["inputs"]
assert i["plane"].startswith("face:Body1|") and i["operation"] == "New Body", i   # drawn on Base's plate, its own body
print("live activate component: OK")
