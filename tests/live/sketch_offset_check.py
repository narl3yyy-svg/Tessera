import json
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
pts, ents = sk["points"], sk["entities"]
offs = [c for c in sk["constraints"] if c["type"] == "offset"]
assert len(offs) == 1, sk["constraints"]
off = offs[0]
assert abs(off["v"] - 1.5) < 1e-9, off
assert len(off["e"]) == 8, off


def box(ids):
    xs = [pts[p][0] for i in ids for p in ents[i]["p"]]
    ys = [pts[p][1] for i in ids for p in ents[i]["p"]]
    return max(xs) - min(xs), max(ys) - min(ys)


ow, oh = box(off["e"][0::2])
cw, ch = box(off["e"][1::2])
assert abs(cw - ow - 3.0) < 1e-6 and abs(ch - oh - 3.0) < 1e-6, (ow, oh, cw, ch)
assert abs(ow - 4.0) < 1e-6 and abs(oh - 3.0) < 1e-6, (ow, oh)   # the original stays
assert not any(c["type"] == "parallel" for c in sk["constraints"]), sk["constraints"]
print("live sketch offset dimension: OK")
