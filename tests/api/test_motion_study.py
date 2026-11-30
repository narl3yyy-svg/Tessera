# Motion Study: joint values at steps in time, played by interpolating; the
# design itself is not changed by playing it.
import json
import math
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-6):
    assert abs(a - b) < tol, (a, b)


cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                      # plate
cmd("tsr.primitive.box", length=1.0, width=2.0, height=3.0, x=10.0, y=10.0)     # block
cmd("tsr.assemble.newComponent", name="Plate", bodies="Body1")
cmd("tsr.assemble.newComponent", name="Block", bodies="Body2")
cmd("tsr.assemble.joint", origin1="Body2|face|10.5,11,0", origin2="Body1|face|2,2,1", type="Slider")
joint = tsr.features()[-1]["id"]
before = tsr.bounding_box("Body2")

# Slide 0 -> 10 mm by half time, then back to 4 mm.
study = {"duration": 4.0, "joints": [joint],
         "steps": [{"t": 0.0, "values": [0.0]}, {"t": 0.5, "values": [1.0]}, {"t": 1.0, "values": [0.4]}]}
tsr.set_motion_study(json.dumps(study))
assert json.loads(tsr.motion_study())["duration"] == 4.0
f = tsr.motion_frame(0.25)
near(f["Body2"][0][2], before[0][2] + 0.5)
f = tsr.motion_frame(0.75)
near(f["Body2"][0][2], before[0][2] + 0.7)
near(tsr.motion_frame(1.0)["Body2"][0][2], before[0][2] + 0.4)
# The design is as it was, and still edits and undoes normally.
assert tsr.bounding_box("Body2") == before, (tsr.bounding_box("Body2"), before)
tsr.edit_feature(joint, slide=0.2)
near(tsr.bounding_box("Body2")[0][2], before[0][2] + 0.2)
tsr.undo()
near(tsr.bounding_box("Body2")[0][2], before[0][2])
near(tsr.motion_frame(0.5)["Body2"][0][2], before[0][2] + 1.0)

# Contact Sets: the frame where the block would sink into the plate is reported.
tsr.set_motion_study(json.dumps({"duration": 1.0, "joints": [joint],
                                 "steps": [{"t": 0.0, "values": [0.0]}, {"t": 1.0, "values": [-0.5]}]}))
tsr.set_contact_set(True, ["Plate", "Block"])
assert tsr.motion_contact(0.0) == ""
assert tsr.motion_contact(1.0) == "Plate meets Block", tsr.motion_contact(1.0)
tsr.set_contact_set(False, ["Plate", "Block"])
assert tsr.motion_contact(1.0) == ""

# Bad studies are refused.
for bad in ({"duration": 1, "joints": [1], "steps": []},                                   # not a joint
            {"duration": 1, "joints": [joint], "steps": [{"t": 0.5, "values": [0]}, {"t": 0.2, "values": [0]}]},
            {"duration": 1, "joints": [joint], "steps": [{"t": 0.0, "values": []}]}):
    try:
        tsr.set_motion_study(json.dumps(bad))
        raise AssertionError("accepted %s" % bad)
    except RuntimeError:
        pass
print("motion study: OK")
