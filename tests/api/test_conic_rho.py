# A conic's rho typed as an expression: kept with the sketch and followed
# when the parameter changes (a fuller curve encloses more).
import json
import tsr

tsr.run_command("tsr.parameters.addUser", name="k", unit="", expression="0.3")
data = {"points": [[0, 0], [0, 0], [2, 2], [4, 0]],
        "entities": [{"type": "spline", "fit": [1, 2, 3], "kind": "conic", "rho": 0.5, "rhoexpr": "k"},
                     {"type": "line", "p": [3, 1]}],
        "constraints": []}
tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(data))
tsr.run_command("tsr.feature.extrude", distance=1.0)


def vol():
    return tsr.mass_properties("Body1")["volume"]


low = vol()
assert 0 < low < 4, low                      # under the corner triangle (area 4)
tsr.set_parameter("k", "0.7")
high = vol()
assert high > low + 0.3 and high < 4, (low, high)
assert json.loads(tsr.sketch_data("Sketch1"))["entities"][0]["rhoexpr"] == "k"
# Out of range: the sketch reports it.
tsr.set_parameter("k", "1.5")
errors = [f["error"] for f in tsr.features() if f["error"]]
assert errors and "rho" in errors[0], tsr.features()
print("conic rho: OK")
