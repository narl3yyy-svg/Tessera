# Version history kept in the .tsr file: save versions with notes, list them,
# restore one, and they all survive closing and opening the file.
import os
import tempfile
import tsr

cmd = tsr.run_command
path = os.path.join(tempfile.mkdtemp(), "bracket.tsr")


def vol():
    return tsr.mass_properties("Body1")["volume"]


try:
    tsr.save_version("too early")
    raise SystemExit("a version without a file was accepted")
except RuntimeError as e:
    assert "file" in str(e), e

cmd("tsr.primitive.box", length=2.0, width=1.0, height=1.0)
tsr.save(path)
assert tsr.save_version("first block") == 1
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=2.0, operation="Join", target="Body1")
assert tsr.save_version("longer") == 2
assert abs(vol() - 3.0) < 1e-9

v = tsr.versions()
assert [x["number"] for x in v] == [1, 2] and [x["note"] for x in v] == ["first block", "longer"], v
assert all(x["time"] and x["app_version"] for x in v), v

# Closed and opened: the history is in the file.
tsr.new_document()
tsr.open(path)
assert [x["note"] for x in tsr.versions()] == ["first block", "longer"]
assert abs(vol() - 3.0) < 1e-9

# Restore version 1: the design as it was then, its history kept; saving it
# as a version makes it the latest.
tsr.restore_version(1)
assert abs(vol() - 2.0) < 1e-9, vol()
assert len(tsr.features()) == 1
assert tsr.save_version("back to the first") == 3
tsr.new_document()
tsr.open(path)
assert abs(vol() - 2.0) < 1e-9
assert [x["number"] for x in tsr.versions()] == [1, 2, 3]
tsr.restore_version(2)
assert abs(vol() - 3.0) < 1e-9

try:
    tsr.restore_version(9)
    raise SystemExit("a missing version was restored")
except RuntimeError as e:
    assert "9" in str(e), e
print("versions: OK")
