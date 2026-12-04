import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.feature.hole" and f["error"] == "", tsr.features()
i = f["inputs"]
pts = [p for p in i["points"].split(";") if p]
assert len(pts) == 1, pts                                   # the edge click placed no hole
assert i["edgeRefs"] != "" and ";" not in i["edgeRefs"].strip(";"), i["edgeRefs"]
assert abs(i["edgeDistance1"] - 2.0) < 0.05, i["edgeDistance1"]
# Editing the distance moves the hole: 5 mm from that edge.
tsr.edit_feature(f["id"], edgeDistance1=0.5)
m = tsr.mass_properties("Body1")
V = 12.0
cx = (V * 2.0 - m["volume"] * m["center"][0]) / (V - m["volume"])
assert abs(cx - 0.5) < 1e-3, cx
print("live hole edge reference: OK")
