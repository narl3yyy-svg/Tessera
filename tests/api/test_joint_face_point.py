# A joint origin on a snap point of a face (Ctrl held over the face): the
# corner, edge middle or round edge centre nearest the click, with the face's
# normal, found again after the face changes.
import tsr

cmd = tsr.run_command


def box(name):
    lo, hi = tsr.bounding_box(name)
    return [round(v, 6) for v in lo + hi]


cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                    # Body1: plate, top at z = 1
cmd("tsr.primitive.box", length=1.0, width=1.0, height=2.0, x=10.0, y=10.0)   # Body2: post
cmd("tsr.assemble.newComponent", name="Plate", bodies="Body1")
cmd("tsr.assemble.newComponent", name="Post", bodies="Body2")

# The plate's top face, near its corner at (4, 4): the post's base centre goes there.
cmd("tsr.assemble.joint", origin1="Body2|face|10.5,10.5,0", origin2="Body1|faceat|3.8,3.9,1;2,2,1", type="Rigid")
j = tsr.features()[-1]
assert j["error"] == "", j
b = box("Body2")
assert abs((b[0] + b[3]) / 2 - 4) < 1e-6 and abs((b[1] + b[4]) / 2 - 4) < 1e-6, b
assert abs(b[2] - 1) < 1e-6 and abs(b[5] - 3) < 1e-6, b      # standing on the top face, along its normal

# The middle of the edge y = 0 instead.
tsr.edit_feature(j["id"], origin2="Body1|faceat|2.2,0.1,1;2,2,1")
b = box("Body2")
assert abs((b[0] + b[3]) / 2 - 2) < 1e-6 and abs((b[1] + b[4]) / 2 - 0) < 1e-6, b

# The plate grows: the point is found again on the changed face (the middle of the same edge).
tsr.edit_feature(tsr.features()[0]["id"], length=6.0)
assert all(f["error"] == "" for f in tsr.features()), tsr.features()
b = box("Body2")
assert abs((b[1] + b[4]) / 2 - 0) < 1e-6 and abs(b[2] - 1) < 1e-6, b

# A hole's rim: the centre of the round edge.
tsr.undo()
cmd("tsr.primitive.cylinder", diameter=1.0, height=1.0, x=10.0, y=0.0)       # Body3: pin
cmd("tsr.assemble.newComponent", name="Pin", bodies="Body3")
cmd("tsr.assemble.joint", origin1="Body3|faceat|10.1,0,1;10,0,1", origin2="Body1|faceat|0.2,0.1,1;2,2,1", type="Rigid")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
c = tsr.mass_properties("Body3")["center"]
assert abs(c[0]) < 1e-6 and abs(c[1]) < 1e-6, c              # the rim's centre on the plate's corner at the origin

# A bad spec is refused with a message.
try:
    cmd("tsr.assemble.joint", origin1="Body2|faceat|nonsense", origin2="Body1|face|2,2,1", type="Rigid")
    raise SystemExit("should have failed")
except SystemExit:
    raise
except Exception as e:
    assert "face point" in str(e), e
print("ok")
