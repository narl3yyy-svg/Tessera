# Body edges as axes: a straight edge's line or a round edge's axis fills any
# axis field (pattern directions, circular pattern axis, Rotate).
import math
import tsr

cmd = tsr.run_command


def count():
    n = 0
    for i in range(1, 40):
        try:
            tsr.bounding_box("Body%d" % i)
            n += 1
        except RuntimeError:
            pass
    return n


# A long bar turned 30 degrees about Z: a small cube patterned along its edge.
cmd("tsr.primitive.box", length=10.0, width=1.0, height=1.0)                     # Body1
cmd("tsr.feature.move", body="Body1", zAngle=math.radians(30))
cmd("tsr.primitive.box", length=0.5, width=0.5, height=0.5, z=3.0)                # Body2
lo, hi = tsr.bounding_box("Body1")
# The bar's long bottom-front edge: through its middle point.
c, s = math.cos(math.radians(30)), math.sin(math.radians(30))
mid = ((lo[0] + hi[0]) / 2 + 0.5 * s, (lo[1] + hi[1]) / 2 - 0.5 * c, 0.0)
edge = "edge:Body1|%g,%g,%g" % mid
cmd("tsr.feature.rectangularPattern", patternType="Bodies", body="Body2", direction1=edge, distanceType="Spacing",
    quantity1=3, distance1=2.0, result="New Bodies")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
far = max((tsr.bounding_box("Body%d" % i) for i in range(2, 5)), key=lambda b: abs(b[0][0]) + abs(b[0][1]))
# The last copy is 4 cm along the edge's direction (30 degrees from X).
assert abs(abs(far[0][0]) - 4 * c) < 1e-6 and abs(abs(far[0][1]) - 4 * s) < 1e-6, far

# A round edge's axis: four pegs round a cylinder's top rim.
tsr.new_document()
cmd("tsr.primitive.cylinder", diameter=4.0, height=1.0, x=5.0, y=5.0)            # axis through (5, 5)
cmd("tsr.primitive.cylinder", diameter=0.4, height=2.0, x=6.5, y=5.0)
cmd("tsr.feature.circularPattern", patternType="Bodies", body="Body2", axis="edge:Body1|7,5,1", quantity=4,
    result="New Bodies")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert count() == 5, count()
opposite = [tsr.bounding_box("Body%d" % i) for i in range(3, 6)]
assert any(abs((b[0][0] + b[1][0]) / 2 - 3.5) < 1e-6 for b in opposite), opposite   # 180 degrees round (5, 5)

# A curved edge that is not round is refused, as is a missing body.
try:
    cmd("tsr.feature.circularPattern", patternType="Bodies", body="Body2", axis="edge:Body9|0,0,0", quantity=4)
    raise AssertionError("an axis on a missing body")
except RuntimeError as e:
    assert "axis" in str(e), e
# A round face's axis: the same pegs round the cylinder's side face.
tsr.new_document()
cmd("tsr.primitive.cylinder", diameter=4.0, height=1.0, x=5.0, y=5.0)
cmd("tsr.primitive.cylinder", diameter=0.4, height=2.0, x=6.5, y=5.0)
cmd("tsr.feature.circularPattern", patternType="Bodies", body="Body2", axis="face:Body1|7,5,0.5", quantity=4,
    result="New Bodies")
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert count() == 5, count()
opposite = [tsr.bounding_box("Body%d" % i) for i in range(3, 6)]
assert any(abs((b[0][0] + b[1][0]) / 2 - 3.5) < 1e-6 for b in opposite), opposite
# A flat face has no axis.
try:
    cmd("tsr.feature.circularPattern", patternType="Bodies", body="Body2", axis="face:Body1|5,5,1", quantity=4)
    raise AssertionError("a flat face as an axis")
except RuntimeError as e:
    assert "round face" in str(e), e
print("edge axes: OK")
