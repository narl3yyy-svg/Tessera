# A picked profile is found again after a sketch edit moves it off the point
# it was picked at (by its size and middle), instead of the feature failing.
import json
import tsr

cmd = tsr.run_command


def two_squares(size):
    pts = [[0, 0], [0, 0], [size, 0], [size, size], [0, size], [3, 0], [4, 0], [4, 1], [3, 1]]
    ents = [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]}, {"type": "line", "p": [3, 4]},
            {"type": "line", "p": [4, 1]}, {"type": "line", "p": [5, 6]}, {"type": "line", "p": [6, 7]},
            {"type": "line", "p": [7, 8]}, {"type": "line", "p": [8, 5]}]
    return json.dumps({"points": pts, "entities": ents, "constraints": []})


cmd("tsr.sketch.create", plane="XY", data=two_squares(1.0))
cmd("tsr.feature.extrude", sketch="Sketch1", profiles="0.9,0.9", distance=1.0)   # near the first square's corner
ext = tsr.features()[-1]
assert len(ext["inputs"]["profiles"].split(",")) == 5, ext["inputs"]["profiles"]   # area and middle kept
assert abs(tsr.mass_properties("Body1")["volume"] - 1.0) < 1e-9
# The first square shrinks to 6 mm: (9, 9) mm is now outside it, but it is still the one extruded.
sk = [f for f in tsr.features() if f["name"] == "Sketch1"][0]
tsr.edit_feature(sk["id"], data=two_squares(0.6))
assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
assert abs(tsr.mass_properties("Body1")["volume"] - 0.36) < 1e-9, tsr.mass_properties("Body1")
lo, hi = tsr.bounding_box("Body1")
assert hi[0] < 1.0, (lo, hi)   # not the other square
print("profile identity: OK")
