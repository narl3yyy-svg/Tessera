import json
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
P = sk["points"]
lines = [e for e in sk["entities"] if e["type"] == "line"]
assert len(lines) == 1, lines                      # the first deleted by hand, the third through its set
xs = sorted(round(P[k][0], 6) for k in lines[0]["p"])
assert xs == [1.0, 4.0] and round(min(P[k][1] for k in lines[0]["p"]), 6) == -2.0, (xs, lines)
sets = json.loads(tsr.selection_sets())
assert len(sets) == 1 and sets[0]["items"][0].startswith("sketch:") and "|#" in sets[0]["items"][0], sets
print("live sketch curve set: OK")
