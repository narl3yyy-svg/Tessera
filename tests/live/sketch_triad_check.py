import json
import tsr
sk = [f for f in tsr.features() if f["command"] == "tsr.sketch.create"][-1]
d = json.loads(sk["inputs"]["data"])
P = d["points"]
corner = [p for p in P if abs(p[0] - 4) < 1e-6 and abs(p[1] - 3) < 1e-6]
assert corner, P
assert len(corner[0]) > 2 and corner[0][2] > 0.1, corner   # risen off the plane
assert all(len(p) < 3 or abs(p[2]) < 1e-9 for p in P if p is not corner[0]), P   # the others stay
print("live sketch triad: OK")
