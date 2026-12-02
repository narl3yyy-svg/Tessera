import json
import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.form.create" and f["error"] == "", tsr.features()
net = json.loads(f["inputs"]["net"])
assert len(net) == 25, len(net)
mid = net[12]
assert abs(mid[0]) < 1e-6 and abs(mid[1]) < 1e-6 and mid[2] > 0.2, mid       # the middle point lifted
assert all(abs(p[2]) < 1e-9 for i, p in enumerate(net) if i != 12), net     # the rest where they were
lo, hi = tsr.bounding_box("Body1")
assert hi[2] > 0.05, (lo, hi)
print("live form edit: OK")
