import tsr
f = tsr.features()[-2]
assert f["command"] == "tsr.primitive.cylinder" and f["error"] == "", tsr.features()
assert f["inputs"]["plane"].startswith("face:Body1|") and f["inputs"]["operation"] == "Join", f["inputs"]
assert abs(f["inputs"]["diameter"] - 1.0) < 0.05, f["inputs"]
lo, hi = tsr.bounding_box("Body1")
assert hi[2] > 2.5, (lo, hi)
# The box on the ground: from corner to corner, a body of its own.
g = tsr.features()[-1]
assert g["command"] == "tsr.primitive.box" and g["error"] == "", tsr.features()
i = g["inputs"]
assert i["plane"] == "XY" and i["operation"] == "New Body", i
assert abs(i["x"] + 1.5) < 0.1 and abs(i["y"] + 0.4) < 0.1, i
assert abs(i["length"] - 1.0) < 0.1 and abs(i["width"] - 0.6) < 0.1, i
lo, hi = tsr.bounding_box("Body2")
assert abs(lo[2]) < 1e-6 and hi[2] > 0, (lo, hi)
print("live place primitive: OK")
