# Pattern Suppress: copies left out by number (the original is 0).
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0)
cmd("tsr.feature.rectangularPattern", patternType="Bodies", body="Body1", direction1="X", quantity1=4,
    distance1=2.0, distanceType="Spacing", quantity2=1, result="New Bodies")
names = lambda: [b for b in ("Body%d" % i for i in range(1, 10)) if _exists(b)]


def _exists(b):
    try:
        tsr.bounding_box(b)
        return True
    except RuntimeError:
        return False


assert len(names()) == 4, names()
p = tsr.features()[-1]
tsr.edit_feature(p["id"], suppress="2")      # the copy at x = 40 mm goes
xs = sorted(round(tsr.bounding_box(b)[0][0], 6) for b in names())
assert xs == [0, 2, 6], xs
tsr.edit_feature(p["id"], suppress="1;3")
xs = sorted(round(tsr.bounding_box(b)[0][0], 6) for b in names())
assert xs == [0, 4], xs
try:
    tsr.edit_feature(p["id"], suppress="1;2;3")
    raise AssertionError("every copy left out yet accepted")
except RuntimeError:
    pass
# Circular, joined: 6 around, two left out.
tsr.new_document()
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=3.0)
cmd("tsr.feature.circularPattern", patternType="Bodies", body="Body1", axis="Z", quantity=6, result="Join",
    suppress="2;4")
assert abs(tsr.mass_properties("Body1")["volume"] - 4.0) < 1e-6, tsr.mass_properties("Body1")
print("pattern suppress: OK")
