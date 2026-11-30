# Ground: a grounded component stays put and the joint moves the other part.
# Create Components from Bodies: one component per loose body.
import tsr

cmd = tsr.run_command


def box(name):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


def near(a, b):
    assert all(abs(x - y) < 1e-6 for x, y in zip(a, b)), (a, b)


cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                      # Body1: plate
cmd("tsr.primitive.box", length=1.0, width=2.0, height=3.0, x=10.0, y=10.0)     # Body2: block
cmd("tsr.assemble.componentsFromBodies")
assert [c["name"] for c in tsr.components()] == ["Body1_Component", "Body2_Component"], tsr.components()
# Nothing left to make components of.
try:
    cmd("tsr.assemble.componentsFromBodies")
    raise AssertionError("made components twice")
except RuntimeError as e:
    assert "already" in str(e), e

tsr.set_grounded("Body2_Component")
assert tsr.is_grounded("Body2_Component")
# Block (grounded) onto the plate: the plate comes to the block instead.
cmd("tsr.assemble.joint", origin1="Body2|face|10.5,11,0", origin2="Body1|face|2,2,1", type="Rigid")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
near(box("Body2"), [10, 10, 0, 11, 12, 3])
near(box("Body1"), [8.5, 9, -1, 12.5, 13, 0])
# Unground: the joint replays the usual way (the block moves).
tsr.set_grounded("Body2_Component", False)
near(box("Body1"), [0, 0, 0, 4, 4, 1])
near(box("Body2"), [1.5, 1, 1, 2.5, 3, 4])
tsr.undo()                                  # grounded again
near(box("Body2"), [10, 10, 0, 11, 12, 3])
# Both grounded: refused with a reason.
tsr.set_grounded("Body1_Component")
assert "grounded" in tsr.features()[-1]["error"], tsr.features()[-1]
print("ground / components from bodies: OK")
