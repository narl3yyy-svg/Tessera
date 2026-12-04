import json
import tsr
f = [x for x in tsr.features() if x["command"] == "tsr.sketch.create"]
assert len(f) == 1, tsr.features()


def lines_of(data):
    sk = json.loads(data)
    P = sk["points"]
    out = [e for e in sk["entities"] if e["type"] == "line" and e.get("projected")]
    assert len(out) == 2, sk["entities"]
    right = [e for e in out if abs(P[e["p"][0]][0] - P[e["p"][1]][0]) < 1e-9]
    front = [e for e in out if abs(P[e["p"][0]][1] - P[e["p"][1]][1]) < 1e-9]
    assert len(right) == 1 and len(front) == 1, out
    return P, right[0], front[0]


P, right, front = lines_of(f[0]["inputs"]["data"])
assert abs(P[right["p"][0]][0] - 4) < 1e-9 and abs(P[front["p"][0]][1]) < 1e-9, (right, front)
assert right.get("source", "").startswith("Body1|"), right     # linked: follows the body
assert not front.get("source"), front                             # Projection Link was off
# The box made 60 mm long: the linked copy moves out, the other stays 40 mm long.
tsr.edit_feature(tsr.features()[0]["id"], length=6.0)
assert all(x["error"] == "" for x in tsr.features()), tsr.features()
P, right, front = lines_of(tsr.sketch_data(f[0]["name"]))
assert abs(P[right["p"][0]][0] - 6) < 1e-9, P[right["p"][0]]
assert sorted(round(P[k][0], 9) for k in front["p"]) == [0, 4], [P[k] for k in front["p"]]
print("live projection link: OK")
