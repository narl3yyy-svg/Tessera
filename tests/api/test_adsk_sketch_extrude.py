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
print("adsk sketch and extrude: OK")
