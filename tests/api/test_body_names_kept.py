# A body keeps the name its feature gave it however the timeline is replayed,
# and a name once given is not handed to another feature's body.
import tsr

cmd = tsr.run_command


def vol(b):
    return round(tsr.mass_properties(b)["volume"], 5)


def exists(b):
    try:
        tsr.mass_properties(b)
        return True
    except Exception:
        return False


def errors():
    return [(f["name"], f["error"]) for f in tsr.features() if f["error"]]


cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)                   # Body1
cmd("tsr.primitive.cylinder", diameter=1.0, height=3.0, x=2.0, y=2.0)         # Body2
cmd("tsr.feature.combine", target="Body1", tools="Body2", operation="Join")   # Body2 consumed
cmd("tsr.primitive.sphere", diameter=1.6, x=2.0, y=2.0, z=3.0)
assert exists("Body3") and not exists("Body2"), "the consumed body's name is not used again"
cmd("tsr.feature.combine", target="Body1", tools="Body3", operation="Cut")
want = vol("Body1")
ids = [f["id"] for f in tsr.features()]

# Suppressing and unsuppressing anything before leaves the design as it was.
for i in ids[:3]:
    tsr.suppress_feature(i, True)
    tsr.suppress_feature(i, False)
    assert errors() == [], errors()
    assert vol("Body1") == want and not exists("Body2") and not exists("Body3")

# With the box suppressed the cylinder is still Body2 (not renamed Body1).
tsr.suppress_feature(ids[0], True)
assert exists("Body2") and not exists("Body1")
tsr.suppress_feature(ids[0], False)
assert errors() == [] and vol("Body1") == want

# Replayed from nothing, and saved and opened: the same names.
tsr.compute_all()
assert errors() == [] and vol("Body1") == want
import os, tempfile
path = os.path.join(tempfile.mkdtemp(), "names.tsr")
tsr.save(path)
tsr.new_document()
tsr.open(path)
tsr.edit_feature(tsr.features()[0]["id"], height=1.0)
tsr.compute_all()
assert errors() == [] and vol("Body1") == want
os.remove(path)
os.rmdir(os.path.dirname(path))

# A feature added with the history rolled back does not take a name that a
# feature after the marker makes.
tsr.new_document()
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.primitive.cylinder", diameter=1.0, height=3.0, x=2.0, y=2.0)
cmd("tsr.feature.combine", target="Body1", tools="Body2", operation="Join")
want = vol("Body1")
tsr.roll_history(1)
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=10.0)
assert exists("Body3") and not exists("Body2")
tsr.roll_history(4)
assert errors() == [], errors()
assert vol("Body1") == want and vol("Body3") == 1.0
print("ok")
