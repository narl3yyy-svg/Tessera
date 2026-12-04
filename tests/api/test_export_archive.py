# Open archive export: one plain ZIP with the design, its bodies as STEP, the
# history script and a manifest; readable with any unzip tool.
import json
import os
import tempfile
import zipfile
import tsr

tsr.run_command("tsr.primitive.box", length=3.0, width=2.0, height=1.0)
tsr.run_command("tsr.primitive.cylinder", diameter=1.0, height=2.0, x=5.0)
d = tempfile.mkdtemp(prefix="tsr-archive-test-")
path = os.path.join(d, "design.zip")
try:
    tsr.export_archive(path)
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None
        names = z.namelist()
        assert names[0] == "manifest.json" and set(names) == {"manifest.json", "design.tsr", "model.step", "history.py"}, names
        m = json.loads(z.read("manifest.json"))
        assert m["format"] == "tessera-archive" and m["bodies"] == ["Body1", "Body2"] and m["features"] == 2, m
        assert [f["name"] for f in m["files"]] == ["design.tsr", "model.step", "history.py"], m
        step = z.read("model.step")
        assert step.startswith(b"ISO-10303-21"), step[:20]
        script = z.read("history.py").decode()
        assert "tsr.primitive.box" in script and "tsr.primitive.cylinder" in script
        z.extract("design.tsr", d)
        z.extract("model.step", d)
    # The design inside opens as the same design.
    tsr.open(os.path.join(d, "design.tsr"))
    assert len(tsr.features()) == 2
    assert abs(tsr.mass_properties("Body1")["volume"] - 6.0) < 1e-9
finally:
    for n in os.listdir(d):
        os.remove(os.path.join(d, n))
    os.rmdir(d)
print("export archive: OK")
