import json
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
lines = [e for e in sk["entities"] if e["type"] == "line"]
assert len(lines) == 5, len(lines)                       # the rectangle and one copy
a, b = (sk["points"][i] for i in lines[4]["p"])
assert abs(a[1] - 4.0) < 1e-6 and abs(b[1] - 4.0) < 1e-6, (a, b)      # 10 mm above the top side
assert sorted([round(a[0], 6), round(b[0], 6)]) == [0.0, 4.0], (a, b)
off = [k for k in sk["constraints"] if k["type"] == "offset"]
assert len(off) == 1 and len(off[0]["e"]) == 2 and abs(off[0]["v"] - 1.0) < 1e-9, off
print("live offset without chain selection: OK")
