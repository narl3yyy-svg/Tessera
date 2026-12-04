# Move/Copy and Align with Move Object: Components: the body clicked brings
# the rest of its component along.
import tsr

cmd = tsr.run_command


def box(name):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


def near(a, b):
    assert all(abs(x - y) < 1e-6 for x, y in zip(a, b)), (a, b)


cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0)                      # Body1
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=0.0, y=0.0, z=1.0)  # Body2, on top
cmd("tsr.primitive.box", length=2.0, width=2.0, height=1.0, x=5.0)               # Body3
cmd("tsr.assemble.newComponent", name="Stack", bodies="Body1;Body2")
cmd("tsr.assemble.newComponent", name="Base", bodies="Body3")

# Bodies (the default): only the body named moves.
cmd("tsr.feature.move", bodies="Body1", moveType="Translate", x=2.0)
near(box("Body1"), [2, 0, 0, 3, 1, 1])
near(box("Body2"), [0, 0, 1, 1, 1, 2])
m = tsr.features()[-1]
assert m["inputs"].get("moveObject", "Bodies") == "Bodies", m["inputs"]

# Components: Body2 comes too; the other component stays.
tsr.edit_feature(m["id"], moveObject="Components")
near(box("Body1"), [2, 0, 0, 3, 1, 1])
near(box("Body2"), [2, 0, 1, 3, 1, 2])
near(box("Body3"), [5, 0, 0, 7, 2, 1])
assert tsr.features()[-1]["inputs"]["bodies"] == "Body1", tsr.features()[-1]["inputs"]   # the pick is kept as it was
assert tsr.features()[-1]["error"] == ""

# Align by components: Body1's bottom face onto Body3's top face; Body2 keeps
# its place on Body1.
tsr.edit_feature(m["id"], moveObject="Bodies", x=0.0)
cmd("tsr.feature.align", **{"from": "Body1|vertex|0,0,0", "to": "Body3|vertex|5,0,1", "object": "Components"})
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]["error"]
near(box("Body1"), [5, 0, 1, 6, 1, 2])
near(box("Body2"), [5, 0, 2, 6, 1, 3])
near(box("Body3"), [5, 0, 0, 7, 2, 1])

# Both picks in one component: refused.
try:
    cmd("tsr.feature.align", **{"from": "Body1|vertex|5,0,1", "to": "Body2|vertex|5,0,3", "object": "Components"})
    raise SystemExit("Align took two picks in one component")
except RuntimeError as e:
    assert "another component" in str(e), e

# Create Copy of a component: the copies are a component of their own.
cmd("tsr.feature.move", bodies="Body2", moveObject="Components", moveType="Translate", y=4.0, copy=True)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]["error"]
comps = {c["name"]: sorted(c["bodies"]) for c in tsr.components()}
assert comps["Stack"] == ["Body1", "Body2"], comps
new = [n for n in comps if n not in ("Stack", "Base")]
assert len(new) == 1 and len(comps[new[0]]) == 2, comps
tops = sorted(box(b)[5] for b in comps[new[0]])
assert tops == [2.0, 3.0] and all(box(b)[1] == 4.0 for b in comps[new[0]]), [box(b) for b in comps[new[0]]]
near(box("Body1"), [5, 0, 1, 6, 1, 2])                    # the originals stay
# Replayed (an earlier feature edited): still one new component, not two.
tsr.edit_feature(m["id"], z=0.0)
assert len(tsr.components()) == 3, tsr.components()
print("move components: OK")
