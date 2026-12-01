# A rectangle sketch extruded (Sketch1, Extrude1), then a box on its own (Box1).
import json
import tsr
r = {"points": [[0, 0], [0, 0], [4, 0], [4, 3], [0, 3]],
     "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                  {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}]}
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(r))
tsr.run_command("tsr.feature.extrude", distance=1.0)
tsr.run_command("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=10.0)
