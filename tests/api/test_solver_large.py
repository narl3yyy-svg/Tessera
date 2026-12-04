# Large sketches: independent shapes are solved apart, and a large group of
# tied shapes with sparse matrices. Both must give what the dense solver
# gives: the same places, the same freedoms, the same determined items.
import json
import math
import random
import time
import tsr


def grid(n, tie=True, loose=()):
    """n dimensioned rectangles in a row (drawn askew), each tied to the last.
    `loose`: rectangles whose width dimension is left out (one freedom each)."""
    pts, ents, cons = [[0, 0]], [], []
    for k in range(n):
        x = k * 3.0
        base = len(pts)
        pts += [[x, 0], [x + 2.1, 0.1], [x + 1.9, 1.1], [x, 0.9]]
        e = len(ents)
        for a, b in ((0, 1), (1, 2), (2, 3), (3, 0)):
            ents.append({"type": "line", "p": [base + a, base + b]})
        cons += [{"type": "horizontal", "e": [e]}, {"type": "horizontal", "e": [e + 2]},
                 {"type": "vertical", "e": [e + 1]}, {"type": "vertical", "e": [e + 3]},
                 {"type": "distance", "e": [e + 1], "v": 1.0}]
        if k not in loose:
            cons.append({"type": "distance", "e": [e], "v": 2.0})
        if k == 0 or not tie:
            cons.append({"type": "fix", "p": [base], "v": x, "v2": 0.0})
        else:
            cons.append({"type": "horizontalDistance", "p": [base - 4, base], "v": 3.0})
            cons.append({"type": "horizontal", "p": [base - 4, base]})
    return {"points": pts, "entities": ents, "constraints": cons}


def same(a, b, what):
    assert a["ok"] and b["ok"], (what, a["message"], b["message"])
    assert a["dof"] == b["dof"], (what, a["dof"], b["dof"])
    assert a["point_fixed"] == b["point_fixed"], what
    assert a["entity_fixed"] == b["entity_fixed"], what
    pa, pb = json.loads(a["data"])["points"], json.loads(b["data"])["points"]
    worst = max(math.hypot(p[0] - q[0], p[1] - q[1]) for p, q in zip(pa, pb))
    assert worst < 1e-6, (what, worst)


# A fully dimensioned chain of 120 rectangles (960 unknowns in one group).
sk = grid(120)
sparse = tsr.sketch_solve(json.dumps(sk))
dense = tsr.sketch_solve(json.dumps(sk), dense=True)
same(sparse, dense, "chain")
assert sparse["dof"] == 0 and all(sparse["point_fixed"]) and all(sparse["entity_fixed"])
P = json.loads(sparse["data"])["points"]
for k in range(120):
    for (x, y), p in zip(((0, 0), (2, 0), (2, 1), (0, 1)), P[1 + 4 * k: 5 + 4 * k]):
        assert abs(p[0] - (3 * k + x)) < 1e-7 and abs(p[1] - y) < 1e-7, (k, p)

# The same with three widths left free: three freedoms, and exactly the
# points they move are not determined (the chain hangs off each rectangle's
# first corner, so only that rectangle's right side is loose).
loose = (7, 60, 111)
sk = grid(120, loose=loose)
sparse = tsr.sketch_solve(json.dumps(sk))
dense = tsr.sketch_solve(json.dumps(sk), dense=True)
same(sparse, dense, "loose widths")
assert sparse["dof"] == 3, sparse["dof"]
free = [i for i, f in enumerate(sparse["point_fixed"]) if not f]
assert free == sorted(1 + 4 * k + c for k in loose for c in (1, 2)), free

# Redundant constraints (each rectangle also gets a parallel pair and an
# equal pair that say nothing new): still solved, no freedoms.
sk = grid(100)
for k in range(100):
    e = 4 * k
    sk["constraints"] += [{"type": "parallel", "e": [e, e + 2]}, {"type": "equal", "e": [e + 1, e + 3]}]
sparse = tsr.sketch_solve(json.dumps(sk))
dense = tsr.sketch_solve(json.dumps(sk), dense=True)
same(sparse, dense, "redundant")
assert sparse["dof"] == 0

# Separate shapes (not tied to each other): the same answers, group by group.
sk = grid(150, tie=False, loose=(3, 77))
split = tsr.sketch_solve(json.dumps(sk))
assert split["ok"] and split["dof"] == 2, (split["ok"], split["dof"], split["message"])
free = [i for i, f in enumerate(split["point_fixed"]) if not f]
assert free == sorted(1 + 4 * k + c for k in (3, 77) for c in (1, 2)), free

# Dragging: one corner of a loose rectangle held somewhere else; only that
# rectangle changes.
sk = grid(120, loose=(60,))
sk["points"][1 + 4 * 60 + 1] = [3 * 60 + 2.6, 0.0]
moved = tsr.sketch_solve(json.dumps(sk), locked=[1 + 4 * 60 + 1])
ref = tsr.sketch_solve(json.dumps(sk), locked=[1 + 4 * 60 + 1], dense=True)
same(moved, ref, "drag")
P = json.loads(moved["data"])["points"]
assert abs(P[1 + 4 * 60 + 2][0] - (180 + 2.6)) < 1e-7, P[1 + 4 * 60 + 2]
assert abs(P[1 + 4 * 61][0] - 183) < 1e-7

# Conflicting dimensions in a large group are reported, not "solved".
sk = grid(120)
sk["constraints"].append({"type": "distance", "e": [4 * 50], "v": 2.5})
bad = tsr.sketch_solve(json.dumps(sk))
assert not bad["ok"] and "conflict" in bad["message"], bad["message"]

# A mixed large sketch: circles tangent to the rectangles' tops, arcs, and
# random loose points; sparse and dense agree.
random.seed(4)
sk = grid(90, loose=(10, 20))
for k in range(0, 90, 3):
    c = len(sk["points"])
    sk["points"].append([3 * k + 1 + random.uniform(-0.2, 0.2), 1.6 + random.uniform(-0.1, 0.1)])
    e = len(sk["entities"])
    sk["entities"].append({"type": "circle", "c": c, "r": 0.45})
    sk["constraints"] += [{"type": "tangent", "e": [4 * k + 2, e]}, {"type": "radius", "e": [e], "v": 0.5}]
    if k % 2 == 0:
        sk["constraints"].append({"type": "horizontalDistance", "p": [1 + 4 * k, c], "v": 1.0})
sparse = tsr.sketch_solve(json.dumps(sk))
dense = tsr.sketch_solve(json.dumps(sk), dense=True)
same(sparse, dense, "mixed")
assert sparse["dof"] == 2 + 15, sparse["dof"]

# And it is fast: 800 rectangles tied in a row solve well inside a second
# (dense matrices took minutes).
sk = grid(800)
t = time.time()
big = tsr.sketch_solve(json.dumps(sk))
took = time.time() - t
assert big["ok"] and big["dof"] == 0, (big["ok"], big["dof"], big["message"])
assert took < 5, took
print("large sketches: sparse and grouped solving agree with dense (%.2f s for 3200 lines): OK" % took)
