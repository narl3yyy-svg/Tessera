import tsr
f = [x for x in tsr.features() if x["command"] == "tsr.feature.shell"]
assert len(f) == 1 and f[0]["error"] == "", tsr.features()
faces = [e for e in f[0]["inputs"]["faces"].split(";") if e]
assert len(faces) == 2, faces
print("live paint selection of faces: OK")
