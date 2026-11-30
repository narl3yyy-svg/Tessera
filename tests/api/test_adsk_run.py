# A script written the way Fusion scripts are: run(context), the user
# interface's messageBox, try / except round it. Run through the host.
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
        sk = root.sketches.add(root.xYConstructionPlane)
        sk.sketchCurves.sketchCircles.addByCenterRadius(adsk.core.Point3D.create(0, 0, 0), 1.0)
        root.features.extrudeFeatures.addSimple(sk.profiles.item(0), adsk.core.ValueInput.createByReal(1.0),
                                                adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
        r = ui.messageBox("Made {} body".format(root.bRepBodies.count), "Script")
        assert r == adsk.core.DialogResults.DialogOK, r
        assert root.bRepBodies.count == 1      # run once, by the host
        print("adsk run: OK")
    except:
        if ui:
            ui.messageBox("Failed:\n{}".format(traceback.format_exc()))
        raise


# The host calls run(context) after running the file, as Fusion does.
assert adsk.core.MessageBoxButtonTypes.YesNoButtonType != adsk.core.MessageBoxButtonTypes.OKButtonType
