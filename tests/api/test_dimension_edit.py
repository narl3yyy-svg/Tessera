# A sketch dimension changed from outside the sketch (the Change Parameters
# table): its value or expression is set and the design rebuilds.
import json
import tsr

cmd = tsr.run_command
sk = {"points": [[0, 0], [0, 0], [4, 0], [4, 3], [0, 3]],
      "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                   {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]}],
      "constraints": [{"type": "fix", "p": [1], "v": 0.0, "v2": 0.0},
                      {"type": "horizontal", "e": [0]}, {"type": "horizontal", "e": [2]},
                      {"type": "vertical", "e": [1]}, {"type": "vertical", "e": [3]},
                      {"type": "distance", "e": [0], "v": 4.0, "name": "d1"},
                      {"type": "distance", "e": [1], "v": 3.0, "name": "d2"}]}
cmd("tsr.sketch.create", plane="XY", data=json.dumps(sk))
cmd("tsr.feature.extrude", distance=1.0)


def vol():
    return tsr.mass_properties("Body1")["volume"]


assert abs(vol() - 12) < 1e-9
tsr.set_sketch_dimension("d1", "50 mm")
assert abs(vol() - 15) < 1e-9, vol()
tsr.set_sketch_dimension("d2", "d1 / 2")          # an expression on another dimension
assert abs(vol() - 12.5) < 1e-9, vol()
tsr.set_sketch_dimension("d1", "60 mm")           # d2 follows
assert abs(vol() - 18) < 1e-9, vol()
tsr.undo()
assert abs(vol() - 12.5) < 1e-9, vol()
for bad in (("d9", "10 mm"), ("d1", "nonsense +"), ("d1", "")):
    try:
        tsr.set_sketch_dimension(*bad)
        raise AssertionError("accepted %r" % (bad,))
    except RuntimeError:
        pass
assert abs(vol() - 12.5) < 1e-9, vol()            # a refused change leaves the design alone
print("sketch dimension edit: OK")
