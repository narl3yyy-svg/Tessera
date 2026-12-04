import json
import tsr
f = [x for x in tsr.features() if x["command"] == "tsr.sketch.create"]
assert len(f) == 1, tsr.features()
sk = json.loads(f[0]["inputs"]["data"])
assert sk["entities"] == [], sk["entities"]
pts = [(round(p[0], 6), round(p[1], 6)) for p in sk["points"][1:]]
assert pts == [(4.0, 0.0)], pts
fixes = [c for c in sk["constraints"] if c["type"].lower() == "fix"]
assert len(fixes) == 1, sk["constraints"]
print("live project point: OK")
