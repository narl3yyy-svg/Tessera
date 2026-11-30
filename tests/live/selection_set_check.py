import json
import tsr
sets = json.loads(tsr.selection_sets())
assert len(sets) == 1 and sets[0]["name"] == "Selection Set 1", sets
items = sets[0]["items"]
assert len(items) == 1 and items[0].startswith("Body1|face|"), items
print("live selection set: OK")
