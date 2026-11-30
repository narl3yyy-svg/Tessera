"""A Fusion-style script: a parametric mounting plate.

Written the way Fusion 360 scripts are (adsk.core / adsk.fusion, run(context)),
using the part of that API Tessera provides. Run it with File > Run Script, or
`tessera-cli --script examples/fusion_style_plate.py`.
"""
import adsk.core
import adsk.fusion
import traceback


def run(context):
    ui = None
    try:
        app = adsk.core.Application.get()
        ui = app.userInterface
        design = adsk.fusion.Design.cast(app.activeProduct)
        root = design.rootComponent

        # Parameters drive the plate.
        params = design.userParameters
        params.add("plate_w", adsk.core.ValueInput.createByString("80 mm"), "mm", "Plate width")
        params.add("plate_d", adsk.core.ValueInput.createByString("50 mm"), "mm", "Plate depth")
        params.add("plate_t", adsk.core.ValueInput.createByString("6 mm"), "mm", "Plate thickness")
        params.add("hole_d", adsk.core.ValueInput.createByString("6.5 mm"), "mm", "Hole diameter")

        # The outline, dimensioned to the parameters.
        sketch = root.sketches.add(root.xYConstructionPlane)
        P = adsk.core.Point3D.create
        rect = sketch.sketchCurves.sketchLines.addTwoPointRectangle(P(0, 0, 0), P(8, 5, 0))
        dims = sketch.sketchDimensions
        w = dims.addDistanceDimension(rect[0].startSketchPoint, rect[0].endSketchPoint,
                                      adsk.fusion.DimensionOrientations.HorizontalDimensionOrientation, P(4, -1, 0))
        d = dims.addDistanceDimension(rect[1].startSketchPoint, rect[1].endSketchPoint,
                                      adsk.fusion.DimensionOrientations.VerticalDimensionOrientation, P(9, 2.5, 0))
        w.parameter.expression = "plate_w"
        d.parameter.expression = "plate_d"

        # A hole near each corner.
        for x, y in ((1, 1), (7, 1), (7, 4), (1, 4)):
            c = sketch.sketchCurves.sketchCircles.addByCenterRadius(P(x, y, 0), 0.325)
            dims.addDiameterDimension(c, P(x + 1, y + 1, 0)).parameter.expression = "hole_d"

        # The plate is the profile with the holes in it: the largest one.
        ext = root.features.extrudeFeatures
        plate = ext.addSimple(sketch.profiles.item(0), adsk.core.ValueInput.createByString("plate_t"),
                              adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
        body = plate.bodies.item(0)

        # Round the four upright corners.
        corners = adsk.core.ObjectCollection.create()
        for e in body.edges:
            p = e.pointOnEdge
            if abs(e.length - 0.6) < 1e-6 and (abs(p.x) < 1e-6 or abs(p.x - 8) < 1e-6):
                corners.add(e)
        fillet = root.features.filletFeatures.createInput()
        fillet.addConstantRadiusEdgeSet(corners, adsk.core.ValueInput.createByString("4 mm"), True)
        root.features.filletFeatures.add(fillet)

        ui.messageBox("Plate made: {:.1f} cm3".format(root.bRepBodies.item(0).volume), "Fusion-style script")
    except:
        if ui:
            ui.messageBox("Failed:\n{}".format(traceback.format_exc()))
        raise
