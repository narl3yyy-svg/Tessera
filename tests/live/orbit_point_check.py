import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.feature.hole" and f["error"] == "", tsr.features()
pts = [p for p in f["inputs"]["points"].split(";") if p]
assert len(pts) == 1, pts
x, y, z = map(float, pts[0].split(","))
# The orbit centre did not move on screen (a pixel or two at most).
assert abs(x - 3.5) < 0.06 and abs(y - 2.5) < 0.06 and abs(z - 1.0) < 1e-6, (x, y, z)
print("live orbit point: OK")
