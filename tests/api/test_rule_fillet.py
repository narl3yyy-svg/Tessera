# Rule Fillet: every sharp edge of a body, inside corners (fillets) and / or
# outside ones (rounds); edges made later by earlier features are included.
import math
import tsr

cmd = tsr.run_command


def vol(n="Body1"):
    return tsr.mass_properties(n)["volume"]


# A 20 mm cube rounded all over with 1 mm: the rounded box's exact volume.
cmd("tsr.primitive.box", length=2.0, width=2.0, height=2.0)
cmd("tsr.feature.ruleFillet", radius=0.1)
r, a = 0.1, 1.8
rounded = a ** 3 + 2 * r * 3 * a * a + math.pi * r * r * 3 * a + 4 / 3 * math.pi * r ** 3
assert abs(vol() - rounded) < 1e-5, (vol(), rounded)

# A plate with a boss: fillets only fill the boss's foot (volume grows),
# rounds only take the outside edges (volume shrinks).
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=1.5, y=1.5, z=1.0, operation="Join")
base = vol()
cmd("tsr.feature.ruleFillet", radius=0.1, rounds=False)
grown = vol() - base
foot = 4 * (1 - math.pi / 4) * 0.01 * 1.0
assert abs(grown - foot) < 0.2 * foot, (grown, foot)
f = tsr.features()[-1]
tsr.edit_feature(f["id"], rounds=True, fillets=False)
assert vol() < base, (vol(), base)
# The boss grows taller: the rule still finds its edges.
tsr.edit_feature(f["id"], fillets=True)
v1 = vol()
tsr.edit_feature(tsr.features()[1]["id"], height=2.0)
assert abs(vol() - v1 - 1.0) < 0.01, (vol(), v1)
assert tsr.features()[-1]["error"] == ""
# Neither ticked: explained.
try:
    tsr.edit_feature(f["id"], rounds=False, fillets=False)
    raise AssertionError("accepted a rule with nothing to round")
except RuntimeError:
    pass
print("rule fillet: OK")

# Between Faces: only the boss's top outline is rounded (4 edges of 10 mm).
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=1.5, y=1.5, z=1.0, operation="Join")
base = vol()
cmd("tsr.feature.ruleFillet", radius=0.1, rule="Between Faces", faces="2,2,2")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
lost = base - vol()
edge = (1 - math.pi / 4) * 0.01 * 1.0
assert 0.8 * 4 * edge < lost < 1.2 * 4 * edge, (lost, 4 * edge)
print("rule fillet between faces: OK")

