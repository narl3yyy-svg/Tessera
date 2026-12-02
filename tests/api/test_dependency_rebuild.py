# Dependency-aware rebuild: an edit rebuilds the features that use what it
# changed; features of other, untouched bodies keep what they made.
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=2.0, width=2.0, height=1.0)                                 # Body1
cmd("tsr.primitive.box", length=2.0, width=2.0, height=1.0, x=5.0)                          # Body2
cmd("tsr.feature.fillet", body="Body2", edges="6,0,1", radius=0.2)                          # on Body2
cmd("tsr.primitive.cylinder", diameter=0.5, height=1.0, x=6.0, y=1.0, z=1.0, operation="Join", target="Body2")
cmd("tsr.feature.fillet", body="Body1", edges="1,0,1", radius=0.2)                          # on Body1
v2 = tsr.mass_properties("Body2")["volume"]
first = tsr.features()[0]["id"]

# Edit the first box: its own fillet rebuilds; the second box, its fillet and
# the cylinder joined to it are kept as they were.
tsr.edit_feature(first, length=3.0)
reused, replayed = tsr.last_replay()
assert replayed == 2 and tsr.last_skipped() == 3, (reused, replayed)   # Box1 and its fillet rebuilt
assert abs(tsr.mass_properties("Body2")["volume"] - v2) < 1e-9
assert all(f["error"] == "" for f in tsr.features()), tsr.features()
lo, hi = tsr.bounding_box("Body1")
assert abs(hi[0] - 3.0) < 1e-9, (lo, hi)

# Edit the second box: everything on Body2 rebuilds, Body1's fillet is kept.
tsr.edit_feature(tsr.features()[1]["id"], height=2.0)
reused, replayed = tsr.last_replay()
assert replayed == 3 and tsr.last_skipped() == 1, (reused, replayed)   # Box2, its fillet, the cylinder
lo, hi = tsr.bounding_box("Body2")
assert abs(hi[2] - 2.0) < 1e-9, (lo, hi)            # the box now as tall as the cylinder's top
assert all(f["error"] == "" for f in tsr.features()), tsr.features()

# The same results as rebuilding everything.
before = {b: tsr.mass_properties(b)["volume"] for b in ("Body1", "Body2")}
tsr.compute_all()
after = {b: tsr.mass_properties(b)["volume"] for b in ("Body1", "Body2")}
assert all(abs(before[b] - after[b]) < 1e-9 for b in before), (before, after)
print("dependency rebuild: OK")
