import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.feature.hole" and f["error"] == "", tsr.features()
pts = [p for p in f["inputs"]["points"].split(";") if p]
assert len(pts) == 1, pts
x, y, z = map(float, pts[0].split(","))
assert abs(x - 3.0) < 1e-9 and abs(y - 1.5) < 1e-9 and abs(z - 1.5) < 1e-9, (x, y, z)   # exactly the centre
print("live hole snap: OK")
