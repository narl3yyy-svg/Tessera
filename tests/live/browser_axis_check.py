import tsr
m = tsr.features()[-1]
assert m["name"].startswith("Move") and m["error"] == "", m
assert m["inputs"]["moveType"] == "Rotate" and m["inputs"]["rotAxis"] == "X", m["inputs"]
lo, hi = tsr.bounding_box("Body1")
got = [round(v, 4) for v in lo + hi]
assert got == [0, -2, 0, 4, 0, 3], got          # the 40 x 30 x 20 box, a quarter turn about X
print("live browser axis: OK")
