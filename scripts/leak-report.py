#!/usr/bin/env python3
# Sorts a LeakSanitizer log into leaks worth reading: each report is grouped
# by its first frame in Tessera's own code (modules/...); the ones whose
# stack is only the Python interpreter, or the Python modules' set-up
# (functions and types registered once and kept for the process), are
# counted apart. Usage: scripts/leak-report.py LOG...
import re
import sys
from collections import defaultdict

ours = defaultdict(lambda: [0, 0, ""])   # first own frame -> [count, bytes, sample stack]
other = defaultdict(lambda: [0, 0])
for path in sys.argv[1:]:
    text = open(path, errors="replace").read()
    for block in re.split(r"\n(?=(?:Direct|Indirect) leak of)", text):
        m = re.match(r"(Direct|Indirect) leak of (\d+) byte", block)
        if not m:
            continue
        size = int(m.group(2))
        frames = [l.strip() for l in block.splitlines()[1:] if l.strip().startswith("#")]
        own = next((f for f in frames if "/Tessera/modules/" in f), None)
        setup = any(w in f for f in frames for w in ("pybind11::detail::", "PyInit_", "pybind11_init_", "pybind11::cpp_function",
                                                      "pybind11::class_", "pybind11::enum_"))
        if own and not setup:
            key = m.group(1) + " " + re.sub(r"^#\d+ 0x[0-9a-f]+ in ", "", own)
            ours[key][0] += 1
            ours[key][1] += size
            ours[key][2] = ours[key][2] or "\n      ".join(frames[:14])
        else:
            lib = "python/pybind11" if any("python" in f or "pybind11" in f for f in frames) else \
                  "occt" if any("libTK" in f for f in frames) else "other"
            other[lib][0] += 1
            other[lib][1] += size
print("leaks through Tessera's code:")
for k, (n, b, stack) in sorted(ours.items(), key=lambda kv: -kv[1][1]):
    print("  %6d bytes in %4d  %s\n      %s" % (b, n, k, stack))
print("elsewhere:")
for k, (n, b) in other.items():
    print("  %6d bytes in %4d  %s" % (b, n, k))
