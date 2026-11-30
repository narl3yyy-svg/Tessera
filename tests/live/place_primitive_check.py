import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.primitive.cylinder" and f["error"] == "", tsr.features()
assert abs(f["inputs"]["x"] - 1.0) < 0.05 and abs(f["inputs"]["z"] - 2.0) < 1e-6, f["inputs"]
assert f["inputs"]["operation"] == "Join", f["inputs"]
lo, hi = tsr.bounding_box("Body1")
assert hi[2] > 2.5, (lo, hi)
print("live place primitive: OK")
