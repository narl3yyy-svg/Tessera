# The adsk shim's common script path, as Fusion scripts write it: a sketch on
# an origin plane, a rectangle and a circle, the largest profile extruded.
import math
import adsk.core
import adsk.fusion

app = adsk.core.Application.get()
design = adsk.fusion.Design.cast(app.activeProduct)
root = design.rootComponent

sketch = root.sketches.add(root.xYConstructionPlane)
lines = sketch.sketchCurves.sketchLines
rect = lines.addTwoPointRectangle(adsk.core.Point3D.create(0, 0, 0), adsk.core.Point3D.create(4, 3, 0))
assert len(rect) == 4
sketch.sketchCurves.sketchCircles.addByCenterRadius(adsk.core.Point3D.create(2, 1.5, 0), 0.5)
assert sketch.profiles.count == 2                    # the plate round the hole, and the disc
plate = sketch.profiles.item(0)                      # largest first
ext = root.features.extrudeFeatures.addSimple(plate, adsk.core.ValueInput.createByReal(1.0),
                                              adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
assert ext.name.startswith("Extrude"), ext.name
assert root.bRepBodies.count == 1
assert abs(root.bRepBodies.item(0).volume - (12 - math.pi * 0.25)) < 1e-6, root.bRepBodies.item(0).volume

# A second sketch on XZ, a line-drawn triangle, cut through with an expression distance.
s2 = root.sketches.add(root.xZConstructionPlane)
l2 = s2.sketchCurves.sketchLines
a, b, c = (adsk.core.Point3D.create(*p) for p in ((1, 0, 0), (3, 0, 0), (2, 0.5, 0)))
l2.addByTwoPoints(a, b)
l2.addByTwoPoints(b, c)
l2.addByTwoPoints(c, a)
assert s2.profiles.count == 1
root.features.extrudeFeatures.addSimple(s2.profiles.item(0), adsk.core.ValueInput.createByString("-50 mm"),
                                        adsk.fusion.FeatureOperations.CutFeatureOperation)
assert root.bRepBodies.item(0).volume < 12 - math.pi * 0.25 - 0.1, root.bRepBodies.item(0).volume
assert root.sketches.count == 2 and root.sketches.item(1).name == s2.name
# The triangle kept its corners (none moved to the sketch origin).
import json, tsr
pts = json.loads(tsr.sketch_data(s2.name))["points"]
assert [1, 0] in [[round(p[0], 9), round(p[1], 9)] for p in pts], pts

# createInput / add: a symmetric extrude, and a revolve about Z.
tsr.new_document()
root = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).rootComponent
s3 = root.sketches.add(root.xYConstructionPlane)
s3.sketchCurves.sketchCircles.addByCenterRadius(adsk.core.Point3D.create(0, 0, 0), 1.0)
ext = root.features.extrudeFeatures
inp = ext.createInput(s3.profiles.item(0), adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
inp.setDistanceExtent(True, adsk.core.ValueInput.createByReal(2.0))
ext.add(inp)
lo, hi = tsr.bounding_box("Body1")
assert abs(lo[2] + 2) < 1e-9 and abs(hi[2] - 2) < 1e-9, (lo, hi)       # symmetric: the distance each side (half length)
s4 = root.sketches.add(root.xZConstructionPlane)
s4.sketchCurves.sketchLines.addTwoPointRectangle(adsk.core.Point3D.create(3, 0, 0), adsk.core.Point3D.create(4, 1, 0))
rev = root.features.revolveFeatures
ri = rev.createInput(s4.profiles.item(0), root.zConstructionAxis, adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
ri.setAngleExtent(False, adsk.core.ValueInput.createByReal(2 * math.pi))
rev.add(ri)
assert abs(root.bRepBodies.item(1).volume - 2 * math.pi * 3.5 * 1.0) < 1e-6, root.bRepBodies.item(1).volume
# An arc closed by a line: a half disc.
s5 = root.sketches.add(root.xYConstructionPlane)
s5.sketchCurves.sketchArcs.addByCenterStartSweep(adsk.core.Point3D.create(10, 0, 0), adsk.core.Point3D.create(11, 0, 0), math.pi)
s5.sketchCurves.sketchLines.addByTwoPoints(adsk.core.Point3D.create(9, 0, 0), adsk.core.Point3D.create(11, 0, 0))
assert s5.profiles.count == 1
# Fillets and chamfers through the shim: a 20 mm cube's top edges rounded 2 mm,
# a bottom edge chamfered 1 mm.
tsr.new_document()
root = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).rootComponent
s6 = root.sketches.add(root.xYConstructionPlane)
s6.sketchCurves.sketchLines.addTwoPointRectangle(adsk.core.Point3D.create(0, 0, 0), adsk.core.Point3D.create(2, 2, 0))
root.features.extrudeFeatures.addSimple(s6.profiles.item(0), adsk.core.ValueInput.createByReal(2.0),
                                        adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
body = root.bRepBodies.item(0)
assert body.edges.count == 12 and body.faces.count == 6 and abs(body.faces.item(0).area - 4) < 1e-9
top = adsk.core.ObjectCollection.create()
for e in body.edges:
    if abs(e.pointOnEdge.z - 2) < 1e-9:
        top.add(e)
assert top.count == 4
fi = root.features.filletFeatures.createInput()
fi.addConstantRadiusEdgeSet(top, adsk.core.ValueInput.createByReal(0.2), True)
root.features.filletFeatures.add(fi)
v = root.bRepBodies.item(0).volume
assert 7.9 < v < 8.0, v
bottom = [e for e in root.bRepBodies.item(0).edges if abs(e.pointOnEdge.z) < 1e-9 and abs(e.pointOnEdge.y) < 1e-9]
assert len(bottom) == 1 and abs(bottom[0].length - 2) < 1e-9
ci = root.features.chamferFeatures.createInput(bottom[0], True)
ci.setToEqualDistance(adsk.core.ValueInput.createByString("1 mm"))
root.features.chamferFeatures.add(ci)
assert abs(root.bRepBodies.item(0).volume - (v - 0.5 * 0.1 * 0.1 * 2)) < 1e-6, root.bRepBodies.item(0).volume
# A construction plane 30 mm up, a sketch on it, a boss extruded from there.
planes = root.constructionPlanes
pi_ = planes.createInput()
pi_.setByOffset(root.xYConstructionPlane, adsk.core.ValueInput.createByReal(3.0))
up = planes.add(pi_)
assert planes.count == 1 and planes.item(0).name == up.name
s7 = root.sketches.add(up)
s7.sketchCurves.sketchCircles.addByCenterRadius(adsk.core.Point3D.create(1, 1, 0), 0.5)
root.features.extrudeFeatures.addSimple(s7.profiles.item(0), adsk.core.ValueInput.createByReal(1.0),
                                        adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
lo, hi = tsr.bounding_box(root.bRepBodies.item(1).name)
assert abs(lo[2] - 3) < 1e-9 and abs(hi[2] - 4) < 1e-9, (lo, hi)
# Points and a fitted spline closed by a line: one profile.
s8 = root.sketches.add(root.xYConstructionPlane)
before = s8.sketchPoints.count
s8.sketchPoints.add(adsk.core.Point3D.create(20, 20, 0))
assert s8.sketchPoints.count == before + 1
pts = adsk.core.ObjectCollection.create()
for x, y in ((10, 0), (11, 1), (12, 0)):
    pts.add(adsk.core.Point3D.create(x, y, 0))
s8.sketchCurves.sketchFittedSplines.add(pts)
s8.sketchCurves.sketchLines.addByTwoPoints(adsk.core.Point3D.create(10, 0, 0), adsk.core.Point3D.create(12, 0, 0))
assert s8.profiles.count == 1
# An extrude's bodies, and Combine: a 10 mm cube cut from a 20 mm one.
tsr.new_document()
root = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).rootComponent
def block(x0, size):
    sk = root.sketches.add(root.xYConstructionPlane)
    sk.sketchCurves.sketchLines.addTwoPointRectangle(adsk.core.Point3D.create(x0, 0, 0),
                                                     adsk.core.Point3D.create(x0 + size, size, 0))
    return root.features.extrudeFeatures.addSimple(sk.profiles.item(0), adsk.core.ValueInput.createByReal(size),
                                                   adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
big = block(0, 2.0).bodies.item(0)
small = block(1.5, 1.0).bodies.item(0)
assert abs(big.volume - 8) < 1e-9 and abs(small.volume - 1) < 1e-9, (big.volume, small.volume)
tools = adsk.core.ObjectCollection.create()
tools.add(small)
ci = root.features.combineFeatures.createInput(big, tools)
ci.operation = adsk.fusion.FeatureOperations.CutFeatureOperation
ci.isKeepToolBodies = False
root.features.combineFeatures.add(ci)
assert root.bRepBodies.count == 1 and abs(root.bRepBodies.item(0).volume - 7.5) < 1e-9, root.bRepBodies.item(0).volume
# Parametric: a rectangle's sides dimensioned, one driven by a user parameter.
tsr.new_document()
design = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct)
root = design.rootComponent
design.userParameters.add("width", adsk.core.ValueInput.createByString("40 mm"), "mm", "")
s9 = root.sketches.add(root.xYConstructionPlane)
r = s9.sketchCurves.sketchLines.addTwoPointRectangle(adsk.core.Point3D.create(0, 0, 0), adsk.core.Point3D.create(4, 3, 0))
dims = s9.sketchDimensions
w = dims.addDistanceDimension(r[0].startSketchPoint, r[0].endSketchPoint,
                              adsk.fusion.DimensionOrientations.HorizontalDimensionOrientation, adsk.core.Point3D.create(2, -1, 0))
h = dims.addDistanceDimension(r[1].startSketchPoint, r[1].endSketchPoint,
                              adsk.fusion.DimensionOrientations.VerticalDimensionOrientation, adsk.core.Point3D.create(5, 1.5, 0))
w.parameter.expression = "width"
assert w.parameter.expression == "width" and w.parameter.name.startswith("d"), (w.parameter.expression, w.parameter.name)
assert abs(h.value - 3) < 1e-9
root.features.extrudeFeatures.addSimple(s9.profiles.item(0), adsk.core.ValueInput.createByReal(1.0),
                                        adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
assert abs(root.bRepBodies.item(0).volume - 12) < 1e-9
design.userParameters.itemByName("width").expression = "60 mm"
assert abs(root.bRepBodies.item(0).volume - 18) < 1e-6, root.bRepBodies.item(0).volume
c = s9.sketchCurves.sketchCircles.addByCenterRadius(adsk.core.Point3D.create(2, 1.5, 0), 0.5)
dd = dims.addDiameterDimension(c, adsk.core.Point3D.create(3, 3, 0))
assert abs(dd.value - 1.0) < 1e-9 and c.centerSketchPoint.geometry.x == 2
# Geometric constraints: a slightly tilted line made level, a second line made
# square to it, and a point put onto the first.
s10 = root.sketches.add(root.xYConstructionPlane)
L = s10.sketchCurves.sketchLines
l1 = L.addByTwoPoints(adsk.core.Point3D.create(20, 0, 0), adsk.core.Point3D.create(24, 0.3, 0))
l2 = L.addByTwoPoints(adsk.core.Point3D.create(24, 0.3, 0), adsk.core.Point3D.create(24.2, 3, 0))
gc = s10.geometricConstraints
gc.addHorizontal(l1)
gc.addPerpendicular(l1, l2)
a0, a1 = l1.startSketchPoint.geometry, l1.endSketchPoint.geometry
b1 = l2.endSketchPoint.geometry
assert abs(a0.y - a1.y) < 1e-6, (a0.y, a1.y)
assert abs(b1.x - a1.x) < 1e-6, (b1.x, a1.x)                       # upright now
pt = s10.sketchPoints.add(adsk.core.Point3D.create(22, 0.5, 0))
gc.addCoincident(pt, l1)
assert abs(pt.geometry.y - l1.startSketchPoint.geometry.y) < 1e-6, (pt.geometry.y, l1.startSketchPoint.geometry.y)
# Patterns of a body: four pegs round Z, then three blocks along X.
tsr.new_document()
root = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).rootComponent
sp = root.sketches.add(root.xYConstructionPlane)
sp.sketchCurves.sketchCircles.addByCenterRadius(adsk.core.Point3D.create(3, 0, 0), 0.25)
peg = root.features.extrudeFeatures.addSimple(sp.profiles.item(0), adsk.core.ValueInput.createByReal(1.0),
                                              adsk.fusion.FeatureOperations.NewBodyFeatureOperation).bodies.item(0)
cp = root.features.circularPatternFeatures
ci = cp.createInput(peg, root.zConstructionAxis)
ci.quantity = adsk.core.ValueInput.createByReal(4)
cp.add(ci)
assert root.bRepBodies.count == 4, root.bRepBodies.count
sb = root.sketches.add(root.xYConstructionPlane)
sb.sketchCurves.sketchLines.addTwoPointRectangle(adsk.core.Point3D.create(10, 0, 0), adsk.core.Point3D.create(11, 1, 0))
blk = root.features.extrudeFeatures.addSimple(sb.profiles.item(0), adsk.core.ValueInput.createByReal(1.0),
                                              adsk.fusion.FeatureOperations.NewBodyFeatureOperation).bodies.item(0)
rp = root.features.rectangularPatternFeatures
ri = rp.createInput(blk, root.xConstructionAxis, adsk.core.ValueInput.createByReal(3), adsk.core.ValueInput.createByReal(2.0),
                    adsk.fusion.PatternDistanceType.SpacingPatternDistanceType)
rp.add(ri)
assert root.bRepBodies.count == 4 + 3, root.bRepBodies.count
# The units manager: database units (cm, radians).
um = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).unitsManager
assert um.defaultLengthUnits == "mm"
assert abs(um.evaluateExpression("25 mm + 1 in", "mm") - 5.04) < 1e-9
assert abs(um.evaluateExpression("10", "mm") - 1.0) < 1e-9          # a bare number in the units given
assert abs(um.convert(1, "in", "mm") - 25.4) < 1e-9
assert um.formatInternalValue(1.5, "mm", True).startswith("15"), um.formatInternalValue(1.5, "mm", True)
print("adsk sketch and extrude: OK")
