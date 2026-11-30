import tsr
f = tsr.features()[-2]
assert f["command"] == "tsr.primitive.cylinder" and f["error"] == "", tsr.features()
assert abs(f["inputs"]["x"] - 1.0) < 0.05 and abs(f["inputs"]["z"] - 2.0) < 1e-6, f["inputs"]
assert f["inputs"]["operation"] == "Join", f["inputs"]
lo, hi = tsr.bounding_box("Body1")
assert hi[2] > 2.5, (lo, hi)
# The box on the ground: where the click met it, a body of its own.
g = tsr.features()[-1]
assert g["command"] == "tsr.primitive.box" and g["error"] == "", tsr.features()
assert abs(g["inputs"]["x"] - 1.0) < 0.1 and abs(g["inputs"]["y"] + 0.4) < 0.1 and abs(g["inputs"]["z"]) < 1e-6, g["inputs"]
assert g["inputs"]["operation"] == "New Body", g["inputs"]
print("live place primitive: OK")
