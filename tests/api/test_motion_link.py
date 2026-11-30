# Motion Link: one joint's motion drives another's (a turn of 360 deg slides
# the other part 10 mm); unlinking leaves it where it is.
import math
import tsr

cmd = tsr.run_command


def box(name):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


def near(a, b):
    assert all(abs(x - y) < 1e-6 for x, y in zip(a, b)), (a, b)


cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                      # Body1 plate
cmd("tsr.primitive.box", length=1.0, width=2.0, height=3.0, x=10.0, y=10.0)     # Body2 turns
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=20.0, y=20.0)     # Body3 slides
cmd("tsr.assemble.componentsFromBodies")
cmd("tsr.assemble.joint", origin1="Body2|face|10.5,11,0", origin2="Body1|face|2,2,1", type="Revolute")
j1 = tsr.features()[-1]["id"]
cmd("tsr.assemble.joint", origin1="Body3|face|20.5,20.5,0", origin2="Body1|face|2,2,1", type="Slider")
j2 = tsr.features()[-1]["id"]
near(box("Body3"), [1.5, 1.5, 1, 2.5, 2.5, 2])

tsr.link_motion(j1, j2, "360 deg", "10 mm")
tsr.edit_feature(j1, rotation=math.pi / 2)          # a quarter turn: 2.5 mm up
assert all(f["error"] == "" for f in tsr.features()), tsr.features()
near(box("Body3"), [1.5, 1.5, 1.25, 2.5, 2.5, 2.25])
tsr.link_motion(j1, j2, "360 deg", "10 mm", reverse=True)
tsr.edit_feature(j1, rotation=-math.pi)              # half a turn back, reversed: 5 mm up
near(box("Body3"), [1.5, 1.5, 1.5, 2.5, 2.5, 2.5])
# Unlink: joint 2 stays put when joint 1 moves on.
tsr.link_motion(j1, j2)
tsr.edit_feature(j1, rotation=0.0)
near(box("Body3"), [1.5, 1.5, 1.5, 2.5, 2.5, 2.5])
for bad in ((j1, j1, "1 deg", "1 mm"), (j1, j2, "0 deg", "1 mm")):
    try:
        tsr.link_motion(*bad)
        raise AssertionError("linked %s" % (bad,))
    except RuntimeError:
        pass
print("motion link: OK")
