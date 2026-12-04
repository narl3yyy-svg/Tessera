import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.assemble.joint" and f["error"] == "", tsr.features()
o = f["inputs"]["origin2"]
assert o.startswith("Body1|faceat|"), f["inputs"]
x, y, z = [float(v) for v in o.split("|")[2].split(";")[0].split(",")]
assert abs(x - 4) < 1e-6 and abs(y - 4) < 1e-6 and abs(z - 1) < 1e-6, o
assert f["inputs"]["origin1"].startswith("Body2|face|"), f["inputs"]
# The block's top face centre sits on that corner of the plate.
lo, hi = tsr.bounding_box("Body2")
assert abs((lo[0] + hi[0]) / 2 - 4) < 1e-6 and abs((lo[1] + hi[1]) / 2 - 4) < 1e-6, (lo, hi)
print("live joint face point: OK")
