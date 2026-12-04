# Patterns and Mirror with the Components type: the body picked brings its
# whole component, and every copy is a component of its own.
import tsr

cmd = tsr.run_command


def box(name):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


def near(a, b):
    assert all(abs(x - y) < 1e-6 for x, y in zip(a, b)), (a, b)


def comps():
    return {c["name"]: sorted(c["bodies"]) for c in tsr.components()}


cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0)                      # Body1
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=0.0, y=0.0, z=1.0)  # Body2, on top
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=0.0, y=5.0)         # Body3, loose
cmd("tsr.assemble.newComponent", name="Stack", bodies="Body1;Body2")

# A loose body has no component to copy.
try:
    cmd("tsr.feature.rectangularPattern", patternType="Components", body="Body3", quantity1=2, distance1=3.0)
    raise SystemExit("patterned the component of a loose body")
except RuntimeError as e:
    assert "no component" in str(e), e

# Three in a row: two copies, each a component of two bodies.
cmd("tsr.feature.rectangularPattern", patternType="Components", body="Body2", direction1="X", quantity1=3,
    distance1=6.0, quantity2=1)
pat = tsr.features()[-1]
assert pat["error"] == "", pat["error"]
c = comps()
assert c["Stack"] == ["Body1", "Body2"], c
new = sorted(n for n in c if n != "Stack")
assert len(new) == 2 and all(len(c[n]) == 2 for n in new), c
assert len({b for n in c for b in c[n]}) == 6, c
first = sorted(box(b) for b in c[new[0]])
near(first[0], [3, 0, 0, 4, 1, 1])
near(first[1], [3, 0, 1, 4, 1, 2])

# Edited to four: three copies, still one component each, nothing left over.
tsr.edit_feature(pat["id"], quantity1=4)
c = comps()
new = sorted(n for n in c if n != "Stack")
assert len(new) == 3 and all(len(c[n]) == 2 for n in new), c
assert len({b for n in c for b in c[n]}) == 8, c
tsr.edit_feature(pat["id"], quantity1=2)
c = comps()
assert len(c) == 2 and len({b for n in c for b in c[n]}) == 4, c
new = sorted(n for n in c if n != "Stack")
try:
    tsr.bounding_box("Body6")
    raise SystemExit("a copy outlived its pattern")
except RuntimeError:
    pass

# Mirror the component across YZ, moved to x = -1.
cmd("tsr.feature.mirror", patternType="Components", body="Body1", plane="YZ", offset=-1.0)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]["error"]
c = comps()
assert len(c) == 3, c
mirrored = [n for n in c if n != "Stack" and n not in new[:1]]
low = sorted(box(b) for n in mirrored for b in c[n])
near(low[0], [-3, 0, 0, -2, 1, 1])
near(low[1], [-3, 0, 1, -2, 1, 2])

# Circular: four round Z, three copies.
cmd("tsr.feature.circularPattern", patternType="Components", body="Body1", axis="Z", quantity=4)
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]["error"]
assert len(comps()) == 6, comps()

# Undo and redo keep the grouping.
tsr.undo()
assert len(comps()) == 3, comps()
tsr.redo()
assert len(comps()) == 6, comps()
print("pattern components ok")
