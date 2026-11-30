# Split Face with a sketch, as in the familiar tool (Splitting Tool: sketch
# curves, Along Vector): the sketch's curves, along its normal, cut the
# picked faces; the body keeps its shape.
import json
import tsr

cmd = tsr.run_command


def props():
    p = tsr.mass_properties("Body1")
    return round(p["volume"], 9), p["faces"]


cmd("tsr.primitive.box", length=4.0, width=3.0, height=2.0)
v0, f0 = props()
assert f0 == 6
# A line across the top (sketched above it): the top becomes two faces.
line = {"points": [[0, 0], [1, -1], [1, 4]], "entities": [{"type": "line", "p": [1, 2]}]}
cmd("tsr.sketch.create", plane="XY", offset=5.0, data=json.dumps(line))
cmd("tsr.feature.splitFace", body="Body1", faces="2,1.5,2", tool="Sketch")
s = tsr.features()[-1]
assert s["error"] == "", s
assert props() == (v0, 7), props()
# A circle on the top's other part: a disc face inside it.
circle = {"points": [[0, 0], [3, 1.5]], "entities": [{"type": "circle", "c": 1, "r": 0.5}]}
cmd("tsr.sketch.create", plane="XY", offset=5.0, data=json.dumps(circle))
cmd("tsr.feature.splitFace", body="Body1", faces="2.5,0.3,2", tool="Sketch")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert props() == (v0, 8), props()
# A sketch on the front plane: its vertical line cuts the front face only.
upright = {"points": [[0, 0], [2, -1], [2, 3]], "entities": [{"type": "line", "p": [1, 2]}]}
cmd("tsr.sketch.create", plane="XZ", data=json.dumps(upright))
cmd("tsr.feature.splitFace", body="Body1", faces="1,0,1", tool="Sketch")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert props() == (v0, 9), props()
# Curves that miss the face are explained.
far = {"points": [[0, 0], [10, 10]], "entities": [{"type": "circle", "c": 1, "r": 0.5}]}
cmd("tsr.sketch.create", plane="XY", offset=5.0, data=json.dumps(far))
try:
    cmd("tsr.feature.splitFace", body="Body1", faces="0.5,1.5,2", tool="Sketch")
except RuntimeError as e:
    assert "do not cross" in str(e), e
else:
    raise AssertionError("split with curves that miss the face")
# Closest Point: a circle round a cylinder, wider than it, at half its
# height. Carried along the sketch's normal it misses the side; laid on the
# side at its nearest points it rings it, cutting the side in two.
tsr.new_document()
cmd("tsr.primitive.cylinder", diameter=4.0, height=2.0)
ring = {"points": [[0, 0], [0, 0]], "entities": [{"type": "circle", "c": 1, "r": 3.0}]}
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(ring))
before = tsr.mass_properties("Body1")
try:
    cmd("tsr.feature.splitFace", body="Body1", faces="2,0,0.5", tool="Sketch")
    raise AssertionError("a ring that misses the side split it along the normal")
except RuntimeError as e:
    assert "do not cross" in str(e), e
cmd("tsr.feature.splitFace", body="Body1", faces="2,0,0.5", tool="Sketch", splitType="Closest Point")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
after = tsr.mass_properties("Body1")
assert after["faces"] > before["faces"], (before, after)
assert abs(after["volume"] - before["volume"]) < 1e-9
# Only chosen curves: of two lines across a box's top, the second alone.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=3.0, height=2.0)
n0 = tsr.mass_properties("Body1")["faces"]
two = {"points": [[0, 0], [1, -1], [1, 4], [3, -1], [3, 4]],
       "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [3, 4]}]}
cmd("tsr.sketch.create", plane="XY", offset=5.0, data=json.dumps(two))
cmd("tsr.feature.splitFace", body="Body1", faces="2,1.5,2", tool="Sketch", curves="2")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert tsr.mass_properties("Body1")["faces"] == n0 + 1, tsr.mass_properties("Body1")
try:
    cmd("tsr.feature.splitFace", body="Body1", faces="0.5,1.5,2", tool="Sketch", curves="5")
    raise AssertionError("a fifth curve accepted")
except RuntimeError as e:
    assert "2 curve(s)" in str(e), e
print("split face by sketch: OK")
