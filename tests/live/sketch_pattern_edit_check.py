import json
import math
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
P, ents = sk["points"], sk["entities"]
circles = [e for e in ents if e["type"] == "circle"]
assert len(circles) == 4, circles
angles = sorted(round(math.degrees(math.atan2(P[c["c"]][1], P[c["c"]][0])) % 360, 6) % 360 for c in circles)
assert angles == [0.0, 90.0, 180.0, 270.0], angles
assert len(sk["patterns"]) == 1 and sk["patterns"][0]["count1"] == 4, sk["patterns"]
print("live sketch pattern edit: OK")
