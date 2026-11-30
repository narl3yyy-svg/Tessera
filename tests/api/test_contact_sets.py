# Contact Sets: with them on, components whose bodies overlap are reported
# (Drive Joints then stops before that); touching does not count.
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                      # plate
cmd("tsr.primitive.box", length=1.0, width=2.0, height=3.0, x=10.0, y=10.0)     # block
cmd("tsr.assemble.newComponent", name="Plate", bodies="Body1")
cmd("tsr.assemble.newComponent", name="Block", bodies="Body2")
cmd("tsr.assemble.joint", origin1="Body2|face|10.5,11,0", origin2="Body1|face|2,2,1", type="Slider")
joint = tsr.features()[-1]["id"]
assert tsr.contact_collision() == ""                    # no contact set yet
tsr.set_contact_set(True, ["Plate", "Block"])
assert tsr.contact_collision() == ""                    # standing on the plate: touching only
tsr.edit_feature(joint, slide=-0.5)                     # 5 mm down into the plate
assert tsr.contact_collision() == "Plate meets Block", tsr.contact_collision()
tsr.set_contact_set(False, ["Plate", "Block"])
assert tsr.contact_collision() == ""
tsr.set_contact_set(True, ["Plate"])                    # one component: nothing to meet
assert tsr.contact_collision() == ""
try:
    tsr.set_contact_set(True, ["Nope"])
    raise AssertionError("unknown component accepted")
except RuntimeError:
    pass
print("contact sets: OK")
