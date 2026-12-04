import json
import math
import tsr
data = tsr.features()[0]["inputs"]["data"]
sk = json.loads(data)
spl = [i for i, e in enumerate(sk["entities"]) if e["type"] == "spline"]
line = [i for i, e in enumerate(sk["entities"]) if e["type"] == "line"]
assert len(spl) == 2 and len(line) == 1, sk["entities"]
rules = [k for k in sk["constraints"] if k["type"] == "handle"]
assert len(rules) == 2, sk["constraints"]
level = [k for k in rules if k["e"] == [spl[0]]]
par = [k for k in rules if k["e"] == [spl[1], line[0]]]
assert len(level) == 1 and level[0].get("v", 0) == 0 and level[0]["p"] == [sk["entities"][spl[0]]["fit"][1]], rules
assert len(par) == 1 and par[0]["v"] == 2 and par[0]["p"] == [sk["entities"][spl[1]]["fit"][1]], rules
# The first spline's end was dragged up, and its middle handle is still level.
end = sk["points"][sk["entities"][spl[0]]["fit"][2]]
assert end[1] > 2.0, end
h = sk["entities"][spl[0]]["handles"][1]
assert abs(h[1]) < 1e-12 and abs(abs(h[0]) - 1) < 1e-9, h
# The second one's runs along the line.
a, b = (sk["points"][i] for i in sk["entities"][line[0]]["p"])
d = (b[0] - a[0], b[1] - a[1])
h = sk["entities"][spl[1]]["handles"][1]
assert abs(h[0] * d[1] - h[1] * d[0]) < 1e-9 * math.hypot(*d) and h[0] > 0, (h, d)
print("live tangent handle constraints: OK")
