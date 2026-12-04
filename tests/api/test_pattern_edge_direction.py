# Rectangular Pattern: a direction picked as a model edge (its line), which
# follows the body when it turns.
import tsr

cmd = tsr.run_command
cmd("tsr.primitive.box", length=4.0, width=2.0, height=1.0)                      # Body1: its edges give directions
cmd("tsr.primitive.cylinder", diameter=0.5, height=0.5, x=0.5, y=0.5, z=1.0)     # Body2: the pin to pattern
cmd("tsr.feature.rectangularPattern", patternType="Bodies", body="Body2", direction1="edge:Body1|2,0,1",
    distanceType="Spacing", quantity1=3, distance1=1.0, result="New Bodies")
f = tsr.features()[-1]
assert f["error"] == "", f
xs = sorted(round(tsr.mass_properties(b)["center"][0], 6) for b in ("Body2", "Body3", "Body4"))
assert [round(x - xs[0], 6) for x in xs] == [0.0, 1.0, 2.0], xs
ys = {round(tsr.mass_properties(b)["center"][1], 6) for b in ("Body2", "Body3", "Body4")}
assert ys == {0.5}, ys
print("ok")
