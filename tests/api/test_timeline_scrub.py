# Dragging the timeline's history marker: the design follows it live in one
# transaction (one undo step, or put back with Escape); and what each feature
# uses, which the timeline keeps a dragged feature from passing.
import json
import tsr
import adsk.core
import adsk.fusion

root = adsk.fusion.Design.cast(adsk.core.Application.get().activeProduct).rootComponent
cmd = tsr.run_command


def vol():
    return sum(root.bRepBodies.item(i).volume for i in range(root.bRepBodies.count))


cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                       # Box1: Body1, 16
stud = {"points": [[0, 0], [1, 1]], "entities": [{"type": "circle", "c": 1, "r": 0.5}]}
cmd("tsr.sketch.create", plane="XY", offset=1.0, data=json.dumps(stud))           # Sketch1
cmd("tsr.feature.extrude", distance=1.0, operation="Join")                        # Extrude1
cmd("tsr.feature.fillet", body="Body1", edges="4,2,0.5", radius=0.2)               # Fillet1
full = vol()

uses = tsr.feature_uses()
assert "Sketch1" in uses.get("Extrude1", []), uses
assert "Box1" in uses.get("Fillet1", []), uses           # it fillets Body1, which Box1 made
assert "Box1" not in uses.get("Sketch1", []), uses        # a plane and a circle: nothing of the box
assert "Fillet1" not in uses.get("Box1", []), uses

# Drag back to just the box and forward to the extrude, then keep it: one undo step.
tsr.begin_history_scrub()
tsr.scrub_history(1)
assert tsr.history_marker() == 1 and abs(vol() - 16) < 1e-9, vol()
tsr.scrub_history(3)
assert tsr.history_marker() == 3 and vol() > 16
tsr.end_history_scrub(True)
assert tsr.history_marker() == 3
tsr.undo()
assert tsr.history_marker() == 4 and abs(vol() - full) < 1e-9, (tsr.history_marker(), vol())

# Escape: everything as it was, nothing to undo for it.
tsr.begin_history_scrub()
tsr.scrub_history(0)
assert root.bRepBodies.count == 0
tsr.end_history_scrub(False)
assert tsr.history_marker() == 4 and abs(vol() - full) < 1e-9

# Dragged and let go where it began: no undo step either.
tsr.begin_history_scrub()
tsr.scrub_history(2)
tsr.scrub_history(4)
tsr.end_history_scrub(True)
tsr.redo()   # the undone roll above comes back: proof nothing new was added
assert tsr.history_marker() == 3, tsr.history_marker()
print("timeline scrub: OK")
