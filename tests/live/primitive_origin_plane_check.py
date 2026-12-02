import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.primitive.cylinder" and f["error"] == "", tsr.features()
i = f["inputs"]
assert i["plane"] == "XZ" and abs(i["diameter"] - 1.2) < 1e-9, i
lo, hi = tsr.bounding_box("Body1")
# Standing out of the XZ plane: its height along Y, round in X and Z.
assert abs(abs(hi[1] - lo[1]) - 1.0) < 1e-6 and abs(hi[0] - lo[0] - 1.2) < 1e-6, (lo, hi)
print("live primitive origin plane: OK")
