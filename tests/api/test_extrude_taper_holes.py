# Taper on a profile with a hole (the hole closes up as the outline widens),
# and on Symmetric and Two Sides extrudes (each side leans from the profile).
import json
import math
import tsr

cmd = tsr.run_command
data = json.dumps({"points": [[0, 0], [0, 0], [4, 0], [4, 3], [0, 3], [2, 1.5]],
                   "entities": [{"type": "line", "p": [1, 2]}, {"type": "line", "p": [2, 3]},
                                {"type": "line", "p": [3, 4]}, {"type": "line", "p": [4, 1]},
                                {"type": "circle", "c": 5, "r": 0.5}]})
h, a = 0.5, 0.1
g = h * math.tan(a)


def cone(r1, r2, height=h):
    return math.pi * height / 3 * (r1 * r1 + r1 * r2 + r2 * r2)


def pyramid(grow, height=h):
    # A 4 x 3 rectangle lofted to itself offset by `grow`.
    a0, a1 = 12.0, (4 + 2 * grow) * (3 + 2 * grow)
    mid = (4 + grow) * (3 + grow)
    return height / 6 * (a0 + 4 * mid + a1)


def ring(**kw):
    tsr.new_document()
    cmd("tsr.sketch.create", plane="XY", data=data)
    cmd("tsr.feature.extrude", profiles="0.3,0.3", **kw)
    assert tsr.features()[-1]["error"] == "", tsr.features()[-1]
    return tsr.mass_properties("Body1")["volume"], tsr.bounding_box("Body1")


v, _ = ring(distance=h, taper=a)
assert abs(v - (pyramid(g) - cone(0.5, 0.5 - g))) < 1e-4, v
v, _ = ring(distance=h, taper=-a)
assert abs(v - (pyramid(-g) - cone(0.5, 0.5 + g))) < 1e-4, v
v, bb = ring(distance=-h, taper=a)
assert abs(v - (pyramid(g) - cone(0.5, 0.5 - g))) < 1e-4, v
assert abs(bb[0][2] + h) < 1e-5 and abs(bb[1][2]) < 1e-5, bb

# Symmetric: the same frustum each way.
v, bb = ring(distance=h, taper=a, direction="Symmetric")
assert abs(v - 2 * (pyramid(g) - cone(0.5, 0.5 - g))) < 1e-4, v
assert abs(bb[0][2] + h) < 1e-5 and abs(bb[1][2] - h) < 1e-5, bb

# Two Sides: side 2 is twice as long, so it widens twice as far.
v, bb = ring(distance=h, taper=a, direction="Two Sides", distance2=2 * h)
want = pyramid(g) - cone(0.5, 0.5 - g) + pyramid(2 * g, 2 * h) - cone(0.5, 0.5 - 2 * g, 2 * h)
assert abs(v - want) < 1e-4, (v, want)
assert abs(bb[0][0] + 2 * g) < 1e-5 and abs(bb[0][2] + 2 * h) < 1e-5, bb
print("ok")
