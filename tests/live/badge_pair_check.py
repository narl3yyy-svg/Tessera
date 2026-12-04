import json
import tsr
sk = json.loads(tsr.features()[0]["inputs"]["data"])
kinds = sorted(c["type"] for c in sk["constraints"])
lines = [e for e in sk["entities"] if e["type"] == "line"]
assert len(lines) == 2, lines                       # the click hit the badge, not the line
assert "equal" in kinds and "parallel" not in kinds, kinds
print("live badge pair: OK")
