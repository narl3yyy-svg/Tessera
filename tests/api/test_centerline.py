# Centerline line type: kept with the sketch, never part of a profile, and
# the axis Revolve picks when the sketch has one.
import json
import math
import tsr

cmd = tsr.run_command
# A 1 x 2 rectangle from x = 1 to 2, a centerline up the Y axis and a plain
# construction line along X (drawn first: the centerline is still chosen).
data = {"points": [[0, 0], [1, 0], [2, 0], [2, 2], [1, 2], [0, -1], [0, 3], [-1, 0], [3, 0]],
        "entities": [{"type": "line", "p": [7, 8], "construction": True},
                     {"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                     {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]},
                     {"type": "line", "p": [5, 6], "centerline": True}]}
cmd("tsr.sketch.create", plane="XY", data=json.dumps(data))
kept = json.loads(tsr.sketch_data("Sketch1")) if hasattr(tsr, "sketch_data") else None
if kept is not None:
    lines = [e for e in kept["entities"] if e.get("centerline")]
    assert len(lines) == 1 and lines[0].get("construction"), kept["entities"]

cmd("tsr.feature.revolve", sketch="Sketch1", axis="Construction line")
f = tsr.features()[-1]
assert f["error"] == "", f
v = tsr.mass_properties("Body1")["volume"]
want = math.pi * (2 ** 2 - 1 ** 2) * 2      # a ring about Y
assert abs(v - want) / want < 1e-3, (v, want)
print("centerline: OK")
