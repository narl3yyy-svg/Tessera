import json
import tsr
sk = [f for f in tsr.features() if f["command"] == "tsr.sketch.create"][-1]
d = json.loads(sk["inputs"]["data"])
made = [e for e in d["entities"] if e.get("included")]
assert made, d["entities"]
P = d["points"]
for e in made:
    for k in e.get("fit") or e.get("p") or []:
        p = P[k]
        assert abs(p[0] - 0.4) < 1e-4, p                     # 4 mm in: moved along the edge
        assert len(p) > 2 and abs(abs(p[2]) - 1.0) < 1e-4, p  # 10 mm below the sketch: the top face
print("live project along an edge: OK")
