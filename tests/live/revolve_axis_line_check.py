import math
import tsr
f = [x for x in tsr.features() if x["command"] == "tsr.feature.revolve"]
assert len(f) == 1 and f[0]["error"] == "", tsr.features()
assert f[0]["inputs"]["axis"] == "Sketch line" and f[0]["inputs"]["axisLine"] == 4, f[0]["inputs"]
# The 20 mm square about its own side: a cylinder of radius 20 mm, 20 mm tall.
v = tsr.mass_properties("Body1")["volume"]
assert abs(v - math.pi * 4 * 2) < 1e-6, v
print("live revolve about a clicked sketch line: OK")
