import json
import tsr
sets = json.loads(tsr.selection_sets())
assert len(sets) == 1, sets
assert sorted(sets[0]["items"]) == ["Body1", "Body2", "Body3"], sets
print("live browser range: OK")
