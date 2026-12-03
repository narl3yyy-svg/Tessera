# Memory and speed check (not part of ctest): a part of ~60 features, then
# rounds of edit / undo / redo / version save, printing resident memory and
# timings after each round. Memory that keeps climbing round after round is
# a leak; the first rounds may grow while caches fill.
#   STRESS_ROUNDS=20 STRESS_VERSIONS=0 tessera-cli --script tests/perf/stress_memory.py
import os
import tempfile
import time

import tsr

cmd = tsr.run_command
rounds = int(os.environ.get("STRESS_ROUNDS", "8"))
versions = os.environ.get("STRESS_VERSIONS", "1") != "0"


def rss_mb():
    with open("/proc/self/status") as f:
        for line in f:
            if line.startswith("VmRSS:"):
                return int(line.split()[1]) / 1024
    return 0.0


def build():
    cmd("tsr.primitive.box", length=30.0, width=20.0, height=2.0)
    for i in range(6):
        for j in range(4):
            cmd("tsr.primitive.cylinder", diameter=1.0, height=4.0, x=3.0 + i * 4.8, y=3.0 + j * 4.6, z=-1.0,
                operation="Cut")
    for i in range(5):
        cmd("tsr.primitive.cylinder", diameter=2.0, height=3.0, x=5.4 + i * 4.8, y=10.0, z=2.0, operation="Join")
    for i in range(5):
        cmd("tsr.primitive.box", length=1.0, width=18.0, height=1.5, x=3.0 + i * 5.5, y=1.0, z=2.0, operation="Join")
    for i in range(20):
        cmd("tsr.primitive.sphere", diameter=0.8, x=2.0 + i * 1.3, y=19.0, z=2.0, operation="Join")


t0 = time.time()
build()
print("built %d features in %.1f s, %.0f MB" % (len(tsr.features()), time.time() - t0, rss_mb()), flush=True)
first = tsr.features()[0]["id"]
work = tempfile.mkdtemp()
base = None
for r in range(rounds):
    t = time.time()
    tsr.edit_feature(first, length=30.0 + (r % 2))      # rebuilds everything after it
    t_edit = time.time() - t
    t = time.time()
    for _ in range(5):
        tsr.undo()
    for _ in range(5):
        tsr.redo()
    t_undo = time.time() - t
    t = time.time()
    tsr.save(os.path.join(work, "s.tsr"))
    if versions:
        tsr.save_version("round %d" % r)
    t_save = time.time() - t
    m = rss_mb()
    if r == 1:
        base = m
    print("round %d: edit %.2f s  undo/redo x10 %.2f s  save+version %.2f s  rss %.0f MB" % (r, t_edit, t_undo, t_save, m),
          flush=True)
if base is not None:
    print("growth after round 1: %.0f MB over %d rounds" % (rss_mb() - base, rounds - 2))
