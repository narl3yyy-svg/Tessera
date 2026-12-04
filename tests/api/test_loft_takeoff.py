# Loft takeoff: the loft leaves an end profile square to it for a distance
# (the canvas handles set these), so a narrowing loft keeps more material.
import json
import tsr

cmd = tsr.run_command


def circle(r):
    return {"points": [[0, 0], [0, 0]], "entities": [{"type": "circle", "c": 1, "r": r}]}


cmd("tsr.sketch.create", plane="XY", data=json.dumps(circle(2.0)))               # Sketch1
cmd("tsr.sketch.create", plane="XY", offset=6.0, data=json.dumps(circle(1.0)))   # Sketch2
cmd("tsr.feature.loft", sections="Sketch1;Sketch2")
f = tsr.features()[-1]
assert f["error"] == "", f
free = tsr.mass_properties("Body1")["volume"]

tsr.edit_feature(f["id"], startTakeoff=1.5)
start = tsr.mass_properties("Body1")["volume"]
assert start > free * 1.02, (free, start)             # the wide end stays wide longer
lo, hi = tsr.bounding_box("Body1")
assert abs(lo[2]) < 1e-6 and abs(hi[2] - 6.0) < 1e-6 and hi[0] < 2.2, (lo, hi)

tsr.edit_feature(f["id"], startTakeoff=0.0, endTakeoff=1.5)
end = tsr.mass_properties("Body1")["volume"]
assert end < free * 0.98, (free, end)                 # the narrow end stays narrow longer

# Too long for the gap between the profiles: refused, the loft is kept.
try:
    tsr.edit_feature(f["id"], endTakeoff=5.0)
    raise SystemExit("an over-long takeoff was accepted")
except RuntimeError:
    pass
print("loft takeoff: OK")
