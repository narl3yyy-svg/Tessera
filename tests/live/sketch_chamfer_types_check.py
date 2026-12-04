import json
import math
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
pts, ents = sk["points"], sk["entities"]
lines = [e for e in ents if e["type"] == "line"]
assert len(lines) == 6, ents


def cuts(corner):
    # The chamfer line near a corner: its ends' distances from the corner.
    for e in lines:
        d = sorted(math.hypot(pts[p][0] - corner[0], pts[p][1] - corner[1]) for p in e["p"])
        if d[1] < 1.5:
            return d
    raise AssertionError("no chamfer at %s" % (corner,))


two = cuts((4.0, 3.0))
assert abs(two[0] - 0.5) < 1e-6 and abs(two[1] - 1.0) < 1e-6, two
ang = cuts((0.0, 3.0))
assert abs(sorted([ang[0], ang[1]])[1] - 0.6) < 1e-6 and abs(ang[0] - 0.6 * math.tan(math.radians(30))) < 1e-6, ang
print("live sketch chamfer types: OK")
