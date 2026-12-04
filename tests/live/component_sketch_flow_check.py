import tsr
fs = [(f["name"], f["error"], f["component"]) for f in tsr.features()]
assert fs == [("Component1", "", ""), ("Sketch1", "", "Component1"), ("Extrude1", "", "Component1")], fs
assert [(c["name"], c["bodies"]) for c in tsr.components()] == [("Component1", ["Body1"])], tsr.components()
assert abs(tsr.mass_properties("Body1")["volume"] - 4 * 3 * 1) < 1e-6
print("live component sketch flow: OK")
