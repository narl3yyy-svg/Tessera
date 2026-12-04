# Thread types: ISO metric fine and pipe (NPT) pitches chosen from the face's
# diameter, and cosmetic threads that leave the geometry alone.
import tsr

cmd = tsr.run_command


def vol(name):
    return tsr.mass_properties(name)["volume"]


# Three M10 x 20 shafts.
for i in range(4):
    cmd("tsr.primitive.cylinder", diameter=1.0, height=2.0, x=3.0 * i)
names = [c for c in ("Body1", "Body2", "Body3", "Body4")]
v0 = vol("Body1")


def thread(i, **kw):
    cmd("tsr.feature.thread", body=names[i], faces="%g,0,1" % (3.0 * i + 0.5), **kw)
    f = tsr.features()[-1]
    assert f["error"] == "", f
    return v0 - vol(names[i])


coarse = thread(0, modeled=True)                                  # 1.5 mm
fine = thread(1, modeled=True, type="ISO Metric Fine")            # 1.25 mm
pipe = thread(2, modeled=True, type="Pipe (NPT pitch)")           # 1/8 NPT: 27 per inch, 0.94 mm
assert coarse > fine > pipe > 0.02, (coarse, fine, pipe)
# A thread's groove area goes with the pitch squared, its length with 1 / pitch.
assert abs(fine / coarse - 1.25 / 1.5) < 0.12, fine / coarse
assert abs(pipe / coarse - (25.4 / 27) / 1.5) < 0.12, pipe / coarse

# Cosmetic (not modeled): recorded, no geometry.
assert abs(thread(3, type="ISO Metric Fine")) < 1e-9
print("thread types: OK")
