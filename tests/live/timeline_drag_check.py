import tsr
names = [f["name"] for f in tsr.features()]
assert names == ["Box1", "Sketch1", "Extrude1"], names
assert tsr.history_marker() == 3, tsr.history_marker()
print("live timeline drag: OK")
