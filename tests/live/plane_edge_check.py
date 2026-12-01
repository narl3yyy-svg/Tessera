import tsr
f = tsr.features()[-1]
assert f["command"] == "tsr.construct.planeAtAngle" and f["error"] == "", tsr.features()
assert f["inputs"]["axis"] == "Edge or axis" and f["inputs"]["line"].startswith("edge:Body1|"), f["inputs"]
print("live plane edge: OK")
