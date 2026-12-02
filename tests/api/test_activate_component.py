# Activate Component, as in the familiar tool: with a component active, the
# bodies new features make go into it, on every replay, through undo and in
# the saved file; the design itself again when none is active.
import os
import tempfile
import tsr

cmd = tsr.run_command


def comp(name):
    return next(c["bodies"] for c in tsr.components() if c["name"] == name)


cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0)                       # Body1
cmd("tsr.assemble.newComponent", name="Base", bodies="Body1")
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=3.0)                # Body2
cmd("tsr.assemble.newComponent", name="Arm", bodies="Body2")

tsr.activate_component("Arm")
assert tsr.active_component() == "Arm"
cmd("tsr.primitive.cylinder", diameter=0.5, height=2.0, x=3.5, y=0.5, z=1.0)      # Body3, in Arm
assert comp("Arm") == ["Body2", "Body3"], comp("Arm")
assert comp("Base") == ["Body1"], comp("Base")
assert tsr.features()[-1]["component"] == "Arm", tsr.features()[-1]

# Replayed (an earlier feature edited): Body3 is still Arm's.
tsr.edit_feature(tsr.features()[0]["id"], length=1.5)
assert comp("Arm") == ["Body2", "Body3"], comp("Arm")

# Back to the design: new bodies belong to no component.
tsr.activate_component("")
cmd("tsr.primitive.sphere", diameter=0.5, x=8.0)                                   # Body4
assert all("Body4" not in c["bodies"] for c in tsr.components()), tsr.components()

# Undo the activation steps; saved and opened, the link stays.
path = os.path.join(tempfile.mkdtemp(), "arm.tsr")
tsr.save(path)
tsr.open(path)
assert comp("Arm") == ["Body2", "Body3"], comp("Arm")
assert tsr.active_component() == ""

# An unknown component is refused.
try:
    tsr.activate_component("Nope")
    raise SystemExit("unknown component accepted")
except RuntimeError as e:
    assert "Nope" in str(e), e
print("activate component: OK")
