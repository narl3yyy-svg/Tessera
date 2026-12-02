import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.feature.hole" and f["error"] == "", tsr.features()
pts = [p for p in f["inputs"]["points"].split(";") if p]
assert len(pts) == 1, pts
x, y, z = map(float, pts[0].split(","))
assert abs(x - 3.0) < 0.15 and abs(y - 2.0) < 0.15 and abs(z - 1.0) < 1e-6, (x, y, z)
print("live hole drag: OK")
