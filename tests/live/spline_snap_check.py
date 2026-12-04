import json
import tsr
data = tsr.features()[0]["inputs"]["data"]
sk = json.loads(data)
spl = [i for i, e in enumerate(sk["entities"]) if e["type"] == "spline"]
lines = [e for e in sk["entities"] if e["type"] == "line"]
assert len(spl) == 1 and len(lines) == 2, sk["entities"]
ties = [k for k in sk["constraints"] if k["type"] == "pointOnEntity" and k["e"] == spl]
assert len(ties) == 1 and ties[0]["p"][0] in lines[0]["p"], sk["constraints"]
circ = [i for i, e in enumerate(sk["entities"]) if e["type"] == "circle"]
on_circle = [k for k in sk["constraints"] if k["type"] == "pointOnEntity" and k["e"] == circ]
assert len(circ) == 1 and len(on_circle) == 1 and on_circle[0]["p"][0] in lines[1]["p"], sk["constraints"]
p = sk["points"][ties[0]["p"][0]]
assert tsr.sketch_curve_distance(data, spl[0], p[0], p[1]) < 1e-7, p
assert 0.5 < p[0] < 1.5 and 0.4 < p[1] < 1.0, p
print("live snap onto a spline: OK")
