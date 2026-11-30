# A sketch drawn on a body's face follows the face when the body changes
# (taller box: the sketch, and what is made from it, rise with its top).
import json
import tsr

cmd = tsr.run_command


def near(a, b, tol=1e-6):
    assert abs(a - b) < tol, (a, b)


cmd("tsr.primitive.box", length=4.0, width=3.0, height=2.0)
box = tsr.features()[-1]
# On the top face (what clicking it gives: normal up, origin over the world origin).
circle = {"points": [[0, 0], [2, 1.5]], "entities": [{"type": "circle", "c": 1, "r": 0.5}], "constraints": []}
cmd("tsr.sketch.create", plane="custom:0,0,2,0,0,1,1,0,0", data=json.dumps(circle))
sk = tsr.features()[-1]
assert sk["inputs"].get("face", "").startswith("Body1|"), sk["inputs"]
cmd("tsr.feature.extrude", distance=1.0, operation="Join")
near(tsr.bounding_box("Body1")[1][2], 3.0)

tsr.edit_feature(box["id"], height=5.0)
assert all(f["error"] == "" for f in tsr.features()), tsr.features()
near(tsr.bounding_box("Body1")[1][2], 6.0)   # the boss sits on the new top

# A sketch on a plane that is no face stays where it is.
cmd("tsr.sketch.create", plane="custom:0,0,10,0,0,1,1,0,0", data=json.dumps(circle))
assert tsr.features()[-1]["inputs"].get("face", "") == ""
print("sketch on face: OK")
