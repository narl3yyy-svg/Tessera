# The drawing's state is kept in the design file, and its change is one undo step.
import json
import os
import tempfile
import tsr

tsr.run_command("tsr.primitive.box", length=2.0, width=2.0, height=2.0)
assert tsr.drawing() == ""
state = json.dumps({"sheet": 0, "section": 1, "title": "Bracket", "dimensions": []})
tsr.set_drawing(state)
assert json.loads(tsr.drawing())["title"] == "Bracket"
tsr.undo()
assert tsr.drawing() == ""
tsr.redo()
path = os.path.join(tempfile.mkdtemp(), "kept.tsr")
tsr.save(path)
tsr.new_document()
assert tsr.drawing() == ""
tsr.open(path)
assert json.loads(tsr.drawing())["section"] == 1
print("drawing kept: OK")
