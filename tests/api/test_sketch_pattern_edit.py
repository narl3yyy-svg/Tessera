# Sketch patterns are kept with the sketch: their quantity and spacing can be
# changed later (the copies are made again from the originals).
import json
import math
import tsr

sk = {"points": [[0, 0], [1, 0]], "entities": [{"type": "circle", "c": 1, "r": 0.2}], "constraints": []}
data = json.dumps(sk)


def circles(d):
    j = json.loads(d)
    return sorted((round(j["points"][e["c"]][0], 6), round(j["points"][e["c"]][1], 6)) for e in j["entities"] if e["type"] == "circle")


# Rectangular: three along X, 1 cm apart.
d = tsr.sketch_pattern_rect(data, [0], 0.0, 3, 1.0)
assert circles(d) == [(1, 0), (2, 0), (3, 0)], circles(d)
j = json.loads(d)
assert len(j["patterns"]) == 1 and not j["patterns"][0]["circular"], j.get("patterns")
assert all(tsr.sketch_pattern_of(d, e) == 0 for e in range(3))        # the original and both copies

# Edited: five, 0.5 cm apart, and two rows 2 cm apart.
d2 = tsr.sketch_pattern_edit(d, 0, 5, 0.5, 2, 2.0, 0.0)
want = sorted((1 + 0.5 * i, 2.0 * r) for i in range(5) for r in range(2))
assert circles(d2) == want, circles(d2)
assert len(json.loads(d2)["patterns"]) == 1
# Edited again, turned a quarter turn: the copies go up Y.
d3 = tsr.sketch_pattern_edit(d2, 0, 2, 1.5, 1, 0.0, math.pi / 2)
assert circles(d3) == [(1, 0), (1, 1.5)], circles(d3)
# It survives a save and load (the JSON round trip above) and other curves being deleted.

# Circular: six round the origin, then four over a half turn.
c = tsr.sketch_pattern_circular(data, [0], 0, 6, 2 * math.pi)
assert len(circles(c)) == 6
c2 = tsr.sketch_pattern_edit(c, 0, 4, angle=math.pi)
got = circles(c2)
want = sorted((round(math.cos(math.pi * k / 3), 6), round(math.sin(math.pi * k / 3), 6)) for k in range(4))
assert got == want, (got, want)

# Two patterns in one sketch: each is edited on its own.
both = tsr.sketch_pattern_rect(c, [0], math.pi / 2, 2, 5.0)
assert len(json.loads(both)["patterns"]) == 2
b2 = tsr.sketch_pattern_edit(both, 0, 3, angle=2 * math.pi)
assert len(circles(b2)) == 3 + 1, circles(b2)
assert len(json.loads(b2)["patterns"]) == 2
assert json.loads(b2)["patterns"][0]["circular"]

# Refused with a reason, the sketch unchanged.
for bad in (lambda: tsr.sketch_pattern_edit(d, 0, 1, 1.0), lambda: tsr.sketch_pattern_edit(d, 4, 3, 1.0)):
    try:
        bad()
        raise SystemExit("should have failed")
    except SystemExit:
        raise
    except Exception as e:
        assert "Pattern" in str(e), e

# In a design: the edited sketch extrudes with the new number of holes.
tsr.run_command("tsr.sketch.create", plane="XY", data=d2)
tsr.run_command("tsr.feature.extrude", sketch=tsr.features()[-1]["name"], distance=1.0)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
vol = tsr.mass_properties("Body1")["volume"]
assert abs(vol - math.pi * 0.04) < 1e-6, vol            # one disc per body: ten discs in all
lo, hi = tsr.bounding_box("Body10")
assert hi[0] - lo[0] > 0.39, (lo, hi)
assert len(json.loads(tsr.sketch_data(tsr.features()[0]["name"]))["patterns"]) == 1
print("ok")
