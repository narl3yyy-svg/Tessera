import math
import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.feature.draft" and f["error"] == "", tsr.features()
assert abs(f["inputs"]["angle"] - math.radians(10)) < 1e-9, f["inputs"]
print("live draft ring: OK")
