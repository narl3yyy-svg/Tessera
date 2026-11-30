# Timeline groups: neighbouring features under one folder; kept in the file,
# undoable, and dropped from when their features are deleted.
import os
import tempfile
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0)
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=2.0)
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=4.0)
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=6.0)
ids = [f["id"] for f in tsr.features()]

tsr.group_features([ids[1], ids[2]])
g = tsr.timeline_groups()
assert g == [{"name": "Group1", "features": [ids[1], ids[2]]}], g
# Only neighbours, and a feature in one group only.
for bad in ([ids[0], ids[2]], [ids[2], ids[3]], [ids[3]]):
    try:
        tsr.group_features(bad)
        raise AssertionError("grouped %s" % bad)
    except RuntimeError:
        pass
tsr.rename_group("Group1", "Holders")
assert tsr.timeline_groups()[0]["name"] == "Holders"
tsr.undo()
assert tsr.timeline_groups()[0]["name"] == "Group1"
tsr.redo()

# Saved with the design.
path = os.path.join(tempfile.mkdtemp(), "groups.tsr")
tsr.save(path)
tsr.new_document()
assert tsr.timeline_groups() == []
tsr.open(path)
assert tsr.timeline_groups()[0]["name"] == "Holders"

# A deleted feature leaves the group; grouping does not change the model.
tsr.delete_feature(ids[2])
assert tsr.timeline_groups()[0]["features"] == [ids[1]]
tsr.ungroup("Holders")
assert tsr.timeline_groups() == []
assert len(tsr.features()) == 3 and all(f["error"] == "" for f in tsr.features())
print("timeline groups: OK")
