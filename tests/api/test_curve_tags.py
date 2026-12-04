# Curve tags: a sketch curve's "id" stays with it through edits of the sketch
# (selection sets name curves by it), copies do not share it, and a tag once
# used is not given again.
import json
import tsr

sk = {"points": [[0, 0], [1, 1], [3, 1], [1, 2], [3, 2], [0, -1], [4, -1]],
      "entities": [{"type": "line", "p": [1, 2], "id": 4},
                   {"type": "line", "p": [3, 4]},
                   {"type": "line", "p": [5, 6], "construction": True, "id": 2}],
      "constraints": [], "nextTag": 7}
out = json.loads(tsr.sketch_mirror(json.dumps(sk), [0, 1], 2))
ents = out["entities"]
assert len(ents) == 5, ents
assert ents[0].get("id") == 4 and "id" not in ents[1] and ents[2].get("id") == 2, ents
tags = [e["id"] for e in ents if "id" in e]
assert len(tags) == len(set(tags)) == 2, ents            # the mirrored copies carry no tag
assert out["nextTag"] == 7, out.get("nextTag")           # tags already used are remembered

# A sketch without tags is written as before (no "id", no "nextTag").
plain = {"points": [[0, 0], [1, 1], [3, 1], [0, -1], [4, -1]],
         "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [3, 4]}], "constraints": []}
back = json.loads(tsr.sketch_mirror(json.dumps(plain), [0], 1))
assert "nextTag" not in back and all("id" not in e for e in back["entities"]), back
print("curve tags: OK")
