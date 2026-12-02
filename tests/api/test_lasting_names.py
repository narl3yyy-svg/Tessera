# Lasting names of faces and edges (topological naming): a fillet keeps to
# the edge it was made on when earlier features change, where matching by
# shape alone would pick another; a guess is flagged as a warning.
import os
import tempfile
import tsr

cmd = tsr.run_command


def kind_at(body, x, y, z):
    """The kind of face nearest a point: 'c' for a cylinder (a fillet's round)."""
    n = tsr.face_name(body, "%g,%g,%g" % (x, y, z))
    return n.split(":", 1)[1][0] if ":" in n else ""


cmd("tsr.primitive.box", length=6.0, width=2.0, height=0.5)                                       # f1: the plate
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=0.5, y=0.5, z=0.5, operation="Join", target="Body1")  # f2: boss A
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=2.5, y=0.5, z=0.5, operation="Join", target="Body1")  # f3: boss B
ids = [f["id"] for f in tsr.features()]
assert tsr.face_name("Body1", "1,1,1.5") == "f%d:p+z" % ids[1]
assert tsr.face_name("Body1", "3,1,1.5") == "f%d:p+z" % ids[2]
assert tsr.edge_name("Body1", "1.5,1,1.5") == "f%d:p+x&f%d:p+z" % (ids[1], ids[1])

# Fillet boss A's top +X edge.
cmd("tsr.feature.fillet", body="Body1", edges="1.5,1,1.5", radius=0.2)
fillet = tsr.features()[-1]
assert "~f%d:p+x&f%d:p+z" % (ids[1], ids[1]) in fillet["inputs"]["edges"], fillet["inputs"]
assert kind_at("Body1", 1.44, 1, 1.44) == "c"

# Move boss A past boss B (to x = 4.5). By position the edge at x = 3.5 (boss
# B's) is now nearest to where the picked one was; by name it is still A's.
tsr.edit_feature(ids[1], x=4.5)
f = tsr.features()[-1]
assert f["error"] == "" and f["warning"] == "", f
assert kind_at("Body1", 5.44, 1, 1.44) == "c"      # A's edge, now at x = 5.5, is round
assert kind_at("Body1", 3.44, 1, 1.44) != "c"      # B's is not

# Each feature rebuilt by that edit (boss A and all after it) reports how
# long it took (shown in the timeline); the plate before it was kept as it was.
assert all(x["build_ms"] >= 0 for x in tsr.features()[1:]), tsr.features()

# Grown and shrunk: still the same edge, no warning.
tsr.edit_feature(ids[0], length=8.0, width=3.0, height=0.8)
tsr.edit_feature(ids[1], z=0.8, height=2.0)
f = tsr.features()[-1]
assert f["error"] == "" and f["warning"] == "", f
assert kind_at("Body1", 5.44, 1, 2.74) == "c"

# Saved and opened: the names are made again by the replay.
path = os.path.join(tempfile.mkdtemp(), "names.tsr")
tsr.save(path)
tsr.open(path)
f = tsr.features()[-1]
assert f["error"] == "" and f["warning"] == "", f
assert kind_at("Body1", 5.44, 1, 2.74) == "c"

# Boss A's +X side made flush with the plate's end (x = 8): the two faces
# merge, so the edge's own name is gone. It is found by the face still there
# (A's top) and the kind of the other (a +X plane), and flagged to check.
tsr.edit_feature(ids[1], x=7.0)
f = tsr.features()[-1]
assert f["error"] == "" and f["warning"] != "", f
assert kind_at("Body1", 7.94, 1, 2.74) == "c"
print("lasting names: OK")
