# Sweep: Path + Guide Rail. A circle swept along a straight path with a rail
# spreading away from it: Scale grows the circle to keep touching the rail (a
# frustum); Stretch only widens it toward the rail; None only keeps it facing
# the rail (a cylinder).
import json
import math
import tsr
import adsk.core
import adsk.fusion

root = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).rootComponent
cmd = tsr.run_command


def sketch(plane, points, entities):
    cmd("tsr.sketch.create", plane=plane, data=json.dumps({"points": points, "entities": entities}))


sketch("XZ", [[0, 0], [0, 0]], [{"type": "circle", "c": 1, "r": 1.0}])                      # Sketch1: profile
sketch("XY", [[0, 0], [0, 0], [0, 10]], [{"type": "line", "p": [1, 2]}])                    # Sketch2: path
sketch("XY", [[0, 0], [1, 0], [2, 10]], [{"type": "line", "p": [1, 2]}])                    # Sketch3: rail

cmd("tsr.feature.sweep", sketch="Sketch1", path="Sketch2", sweepType="Path + Guide Rail", rail="Sketch3")
v = root.bRepBodies.item(0).volume
frustum = math.pi * 10 / 3 * (1 + 2 + 4)
assert abs(v - frustum) / frustum < 0.01, (v, frustum)

cmd("tsr.feature.sweep", sketch="Sketch1", path="Sketch2", sweepType="Path + Guide Rail", rail="Sketch3",
    profileScaling="None", operation="New Body")
v2 = root.bRepBodies.item(1).volume
assert abs(v2 - math.pi * 10) / (math.pi * 10) < 0.01, v2

# Stretch: the circle stretches toward the rail only, into ellipses whose
# half-width toward it goes 1 -> 2 while across it stays 1: volume pi*10*1.5.
cmd("tsr.feature.sweep", sketch="Sketch1", path="Sketch2", sweepType="Path + Guide Rail", rail="Sketch3",
    profileScaling="Stretch", operation="New Body")
b3 = root.bRepBodies.item(2)
v3 = b3.volume
assert abs(v3 - 15 * math.pi) / (15 * math.pi) < 0.01, v3
lo, hi = tsr.bounding_box(b3.name)
assert abs(hi[0] - 2) < 0.02 and abs(lo[0] + 2) < 0.02, (lo, hi)    # the far end: 2 across X both ways
assert abs(hi[2] - 1) < 0.02 and abs(lo[2] + 1) < 0.02, (lo, hi)    # Z (across the rail) unchanged

# A missing rail is refused with a reason.
try:
    cmd("tsr.feature.sweep", sketch="Sketch1", path="Sketch2", sweepType="Path + Guide Rail")
    raise SystemExit("no rail accepted")
except RuntimeError as e:
    assert "Guide rail" in str(e), e
print("sweep rail: OK")
