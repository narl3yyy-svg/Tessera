#!/usr/bin/env python3
"""Live GUI driver for Tessera: injects real X11 mouse and keyboard events
(XTest) into a running `tessera --live-geometry FILE` and reads where its
widgets and the sketch are from FILE.

Runs on an X display (e.g. XWayland inside `kwin_wayland --virtual`).
Usage: xdrive.py GEOMETRY_FILE SCRIPT_FILE

Script lines (blank lines and # comments ignored):
  wait MS                    pause
  waitfor NAME [MS]          until a widget named NAME is visible
  click NAME                 left click the centre of widget NAME
  dclick NAME                double click it
  rclick NAME                right-click it (a widget or an open menu's entry)
  vclick FX FY               click the canvas at fractions of its width/height
  vrclick FX FY              right-click the canvas there (marking menu)
  plane XY|XZ|YZ             click that origin plane (while Create Sketch asks for one)
  pmove XY|XZ|YZ             move the pointer over that origin plane (hover)
  sclick X Y                 click sketch coordinates (mm) of the open sketch
  wclick X Y Z               click a world point (mm), e.g. on a face of a body
  wmark X Y Z / mclick       remember where a world point is on screen now / click that spot later
  choose NAME INDEX          pick the INDEX-th entry (from 0) of combo box NAME
  check NAME                 toggle checkbox NAME (clicks its box)
  smove X Y                  move the pointer there (hover)
  sdrag X1 Y1 X2 Y2          press at one sketch point, drag to another, release
  spress X Y / srelease      press (and hold) / release the left button at a sketch point
  wbox X1 Y1 Z1 X2 Y2 Z2 window|cross   selection box round a world box (mm)
  wlasso X1 Y1 Z1 X2 Y2 Z2   a freeform outline dragged round a world box (mm) on screen
  vdrag FX1 FY1 FX2 FY2      the same in canvas fractions
  wdrag NAME DX DY           press on widget NAME, drag by DX, DY pixels, release
  adrag DX DY                drag the in-canvas arrow by DX, DY pixels
  a2drag DX DY               drag the second arrow (Two Sides extrude)
  tclick NAME                click a feature in the timeline
  tup                        let the left button go where the pointer is
  vdrag FX1 FY1 FX2 FY2       drag in the canvas (fractions of its size): a selection box
  tdrag ITEM TARGET [hold]   drag a timeline item onto another (History_Marker for the marker);
                             hold: keep the button down (tup lets go)
  bclick / brclick / bdclick TEXT   click / right-click / double-click a Browser item
  key KEY                    press a key: Tab, Return, Escape, a, ctrl+z, shift+Tab ...
  hold KEY / release KEY     keep a key down (ctrl, shift, alt or a key name) / let it go
  srclick X Y                right-click sketch coordinates (mm)
  wrclick X Y Z              right-click a world point (mm)
  type TEXT                  type text (rest of the line)
  shot FILE                  ask the app to save a screenshot to FILE
  expect NAME                fail unless widget NAME is visible
  expectnot NAME             fail if widget NAME is visible
  menu BUTTON ITEM           open a split button's menu (its arrow) and pick ITEM
  whold X Y Z MS             press at a world point, keep still MS ms, release
  wdclick X Y Z              double-click a world point (mm)
  wpdrag X1 Y1 Z1 X2 Y2 Z2   press at one world point (mm), drag to another, release
  wmove X Y Z                move the pointer to a world point (mm)
  expecttip TEXT             wait up to 4 s for the tooltip TEXT
  expectreadout TEXT         wait up to 3 s for the status bar's selection measurement to contain TEXT
"""
import ctypes
import json
import math
import os
import sys
import time

x11 = ctypes.CDLL("libX11.so.6")
xtst = ctypes.CDLL("libXtst.so.6")
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
x11.XStringToKeysym.restype = ctypes.c_ulong
x11.XStringToKeysym.argtypes = [ctypes.c_char_p]
x11.XKeysymToKeycode.restype = ctypes.c_ubyte
x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
x11.XFlush.argtypes = [ctypes.c_void_p]
x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_ulong]
xtst.XTestFakeButtonEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
xtst.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]

dpy = x11.XOpenDisplay(None)
if not dpy:
    sys.exit("xdrive: cannot open the X display (is DISPLAY set?)")

GEOM = sys.argv[1]


def shot_path(p):
    # Screenshots named under /tmp go to $LIVE_SHOT_DIR when it is set (the
    # tests set it to a folder in the build), so test runs leave /tmp clean.
    d = os.environ.get("LIVE_SHOT_DIR")
    if d and os.path.abspath(p).startswith("/tmp/"):
        os.makedirs(d, exist_ok=True)
        return os.path.join(d, os.path.basename(p))
    return os.path.abspath(p)


def geometry(timeout=5.0):
    end = time.time() + timeout
    while True:
        try:
            with open(GEOM) as f:
                return json.load(f)
        except (OSError, ValueError):
            if time.time() > end:
                sys.exit("xdrive: no geometry from the app in " + GEOM)
            time.sleep(0.1)


def flush():
    x11.XSync(dpy, 0)


def move(x, y):
    xtst.XTestFakeMotionEvent(dpy, -1, int(round(x)), int(round(y)), 0)
    flush()
    time.sleep(0.03)


def button(down, which=1):
    xtst.XTestFakeButtonEvent(dpy, which, 1 if down else 0, 0)
    flush()
    time.sleep(0.04)


def click(x, y, times=1):
    move(x, y)
    for _ in range(times):
        button(True)
        button(False)
    time.sleep(0.15)


def drag(x1, y1, x2, y2, steps=20):
    move(x1, y1)
    button(True)
    for i in range(1, steps + 1):
        move(x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps)
    button(False)
    time.sleep(0.2)


def keycode(name):
    sym = x11.XStringToKeysym(name.encode())
    if not sym:
        sys.exit("xdrive: unknown key " + name)
    return x11.XKeysymToKeycode(dpy, sym)


MODS = {"ctrl": "Control_L", "shift": "Shift_L", "alt": "Alt_L"}


def key(spec):
    parts = spec.split("+")
    mods = [keycode(MODS[p]) for p in parts[:-1]]
    k = keycode(parts[-1])
    for m in mods:
        xtst.XTestFakeKeyEvent(dpy, m, 1, 0)
    xtst.XTestFakeKeyEvent(dpy, k, 1, 0)
    xtst.XTestFakeKeyEvent(dpy, k, 0, 0)
    for m in reversed(mods):
        xtst.XTestFakeKeyEvent(dpy, m, 0, 0)
    flush()
    time.sleep(0.05)


CHARS = {" ": "space", ".": "period", "-": "minus", "/": "slash", "*": "asterisk", "+": "plus",
         "(": "parenleft", ")": "parenright", ",": "comma", "_": "underscore", "^": "asciicircum"}
SHIFTED = set("*+()_^") | set("ABCDEFGHIJKLMNOPQRSTUVWXYZ")


def type_text(text):
    for ch in text:
        name = CHARS.get(ch, ch)
        key(("shift+" if ch in SHIFTED else "") + name)


def widget(name, g=None):
    r = (g or geometry())["widgets"].get(name)
    if r is None:
        sys.exit("xdrive: no visible widget named '%s'" % name)
    if g is None:
        # A panel may still be laying itself out after the last key or click
        # (a row shown or hidden moves the buttons under it): wait until the
        # widget stays where it is.
        end = time.time() + 2
        while time.time() < end:
            time.sleep(0.25)
            now = geometry()["widgets"].get(name)
            if now is None or now == r:
                break
            r = now
    return r[0] + r[2] / 2, r[1] + r[3] / 2


def canvas(fx, fy):
    v = geometry()["viewport"]
    return v[0] + v[2] * fx, v[1] + v[3] * fy


def sketch_point(x_mm, y_mm):
    g = geometry()
    s = g.get("sketch")
    if not s:
        sys.exit("xdrive: no sketch is open")
    o, ax, ay = s["o"], s["x"], s["y"]   # screen positions of (0,0), (10,0), (0,10) mm
    return (o[0] + (ax[0] - o[0]) * x_mm / 10 + (ay[0] - o[0]) * y_mm / 10,
            o[1] + (ax[1] - o[1]) * x_mm / 10 + (ay[1] - o[1]) * y_mm / 10)


def world_point(x, y, z):
    w = geometry()["world"]
    o = w["o"]
    sx = o[0] + sum((w[k][0] - o[0]) * v / 10 for k, v in (("x", x), ("y", y), ("z", z)))
    sy = o[1] + sum((w[k][1] - o[1]) * v / 10 for k, v in (("x", x), ("y", y), ("z", z)))
    return sx, sy


def main():
    with open(sys.argv[2]) as f:
        lines = f.read().splitlines()
    for n, raw in enumerate(lines, 1):
        line = raw.split("#", 1)[0].strip() if not raw.strip().startswith("type ") else raw.strip()
        if not line:
            continue
        cmd, _, rest = line.partition(" ")
        a = rest.split()
        print("xdrive:", n, line, flush=True)
        if cmd == "wait":
            time.sleep(float(a[0]) / 1000)
        elif cmd == "waitfor":
            end = time.time() + (float(a[1]) / 1000 if len(a) > 1 else 5)
            while a[0] not in geometry()["widgets"]:
                if time.time() > end:
                    sys.exit("xdrive: line %d: '%s' did not appear" % (n, a[0]))
                time.sleep(0.1)
        elif cmd == "click":
            click(*widget(a[0]))
        elif cmd == "dclick":
            click(*widget(a[0]), times=2)
        elif cmd == "rclick":
            move(*widget(a[0]))
            button(True, 3)
            button(False, 3)
            time.sleep(0.3)
        elif cmd == "vclick":
            click(*canvas(float(a[0]), float(a[1])))
        elif cmd == "vdrag":
            p, q = canvas(float(a[0]), float(a[1])), canvas(float(a[2]), float(a[3]))
            drag(p[0], p[1], q[0], q[1])
        elif cmd == "plane":
            end = time.time() + 5
            while a[0] not in geometry().get("planes", {}):
                if time.time() > end:
                    sys.exit("xdrive: line %d: no origin planes to pick" % n)
                time.sleep(0.1)
            p = geometry()["planes"][a[0]]
            click(p[0], p[1])
        elif cmd == "pmove":
            end = time.time() + 5
            while a[0] not in geometry().get("planes", {}):
                if time.time() > end:
                    sys.exit("xdrive: line %d: no origin planes to hover" % n)
                time.sleep(0.1)
            p = geometry()["planes"][a[0]]
            move(p[0], p[1])
        elif cmd in ("hold", "release"):
            xtst.XTestFakeKeyEvent(dpy, keycode(MODS.get(a[0], a[0])), 1 if cmd == "hold" else 0, 0)
            x11.XFlush(dpy)
            time.sleep(0.15)
        elif cmd == "srclick":
            move(*sketch_point(float(a[0]), float(a[1])))
            button(True, 3)
            button(False, 3)
            time.sleep(0.3)
        elif cmd == "wrclick":
            move(*world_point(float(a[0]), float(a[1]), float(a[2])))
            button(True, 3)
            button(False, 3)
            time.sleep(0.3)
        elif cmd == "vrclick":
            x, y = canvas(float(a[0]), float(a[1]))
            move(x, y)
            button(True, 3)
            button(False, 3)
            time.sleep(0.3)
        elif cmd == "wbox":
            # A selection box round a world-space box (mm): its 8 corners on
            # screen plus a margin; "window" drags left to right, "cross"
            # right to left.
            lo, hi = [float(v) for v in a[0:3]], [float(v) for v in a[3:6]]
            pts = [world_point(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
            x0, x1 = min(p[0] for p in pts) - 25, max(p[0] for p in pts) + 25
            y0, y1 = min(p[1] for p in pts) - 25, max(p[1] for p in pts) + 25
            if a[6] == "window":
                drag(x0, y0, x1, y1)
            else:
                drag(x1, y0, x0, y1)
        elif cmd == "wlasso":
            # The world box's outline on screen (the hull of its corners),
            # pushed out 20 px, dragged as one stroke from its leftmost
            # corner (Freeform Selection).
            lo, hi = [float(v) for v in a[0:3]], [float(v) for v in a[3:6]]
            pts = sorted(set((round(p[0], 1), round(p[1], 1)) for p in
                             (world_point(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2]))))

            def cross(o, p, q):
                return (p[0] - o[0]) * (q[1] - o[1]) - (p[1] - o[1]) * (q[0] - o[0])
            lower, upper = [], []
            for p in pts:
                while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
                    lower.pop()
                lower.append(p)
            for p in reversed(pts):
                while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
                    upper.pop()
                upper.append(p)
            hull = lower[:-1] + upper[:-1]   # starts at the leftmost point
            cx = sum(p[0] for p in hull) / len(hull)
            cy = sum(p[1] for p in hull) / len(hull)
            out = []
            for p in hull:
                d = math.hypot(p[0] - cx, p[1] - cy) or 1
                out.append((p[0] + (p[0] - cx) / d * 20, p[1] + (p[1] - cy) / d * 20))
            out.append(out[0])
            move(*out[0])
            button(True)
            for p, q in zip(out, out[1:]):
                for k in range(1, 9):
                    move(p[0] + (q[0] - p[0]) * k / 8, p[1] + (q[1] - p[1]) * k / 8)
            button(False)
            time.sleep(0.2)
        elif cmd == "menu":
            # A split button's arrow (its right edge), then the entry.
            r = geometry()["widgets"].get(a[0])
            if not r:
                sys.exit("xdrive: line %d: no widget %s" % (n, a[0]))
            click(r[0] + r[2] - 5, r[1] + r[3] / 2)
            end = time.time() + 3
            while a[1] not in geometry()["widgets"]:
                if time.time() > end:
                    sys.exit("xdrive: line %d: no menu entry %s" % (n, a[1]))
                time.sleep(0.1)
            time.sleep(0.2)
            click(*widget(a[1]))
            # The menu must be gone before the next click, or it takes it.
            end = time.time() + 3
            while a[1] in geometry()["widgets"] and time.time() < end:
                time.sleep(0.05)
            time.sleep(0.3)
        elif cmd == "whold":
            # Press at a world point and keep still for MS milliseconds, then let go.
            move(*world_point(float(a[0]), float(a[1]), float(a[2])))
            button(True)
            time.sleep(float(a[3]) / 1000)
            button(False)
            time.sleep(0.3)
        elif cmd == "expectreadout":
            # The status bar's measurement of the selection, within 3 s.
            want = " ".join(a)
            end = time.time() + 3
            while want not in geometry().get("readout", ""):
                if time.time() > end:
                    sys.exit("xdrive: line %d: readout %r, not %r" % (n, geometry().get("readout", ""), want))
                time.sleep(0.1)
        elif cmd == "wpdrag":
            # Press at one world point, move to another as a hand would, let go.
            x1, y1 = world_point(float(a[0]), float(a[1]), float(a[2]))
            x2, y2 = world_point(float(a[3]), float(a[4]), float(a[5]))
            move(x1, y1)
            time.sleep(0.2)
            button(True)
            for i in range(1, 25):
                move(x1 + (x2 - x1) * i / 24, y1 + (y2 - y1) * i / 24)
                time.sleep(0.03)
            time.sleep(0.2)
            button(False)
            time.sleep(0.4)
        elif cmd == "wdclick":
            click(*world_point(float(a[0]), float(a[1]), float(a[2])), times=2)
        elif cmd == "wclick":
            click(*world_point(float(a[0]), float(a[1]), float(a[2])))
        elif cmd == "wmark":
            # Remember where a world point is on screen now (mclick clicks there later).
            marked = world_point(float(a[0]), float(a[1]), float(a[2]))
        elif cmd == "mclick":
            click(*marked)
        elif cmd in ("bclick", "brclick", "bdclick"):
            a = [" ".join(a).replace("_", " ")]   # Browser names may have spaces: Named_Views
            end = time.time() + 5
            while a[0] not in geometry().get("browser", {}):
                if time.time() > end:
                    sys.exit("xdrive: line %d: no browser item %s" % (n, a[0]))
                time.sleep(0.1)
            x, y = geometry()["browser"][a[0]]
            if cmd == "brclick":
                move(x, y)
                button(True, 3)
                button(False, 3)
            else:
                click(x, y, 2 if cmd == "bdclick" else 1)
            time.sleep(0.3)
        elif cmd == "tdrag":
            # Drag a timeline item (feature or "History Marker") onto another:
            # slowly, as a hand would, so Qt's drag starts and follows.
            tl = geometry().get("timeline", {})
            name, target = a[0].replace("_", " "), a[1].replace("_", " ")
            if name not in tl or target not in tl:
                sys.exit("xdrive: line %d: no timeline item %s or %s" % (n, name, target))
            (x1, y1), (x2, y2) = tl[name], tl[target]
            move(x1, y1)
            button(True)
            for i in range(1, 31):
                move(x1 + (x2 - x1) * i / 30, y1 + (y2 - y1) * i / 30)
                time.sleep(0.02)
            time.sleep(0.2)
            if len(a) < 3 or a[2] != "hold":
                button(False)
            time.sleep(0.5)
        elif cmd == "tclick":
            end = time.time() + 5
            while a[0] not in geometry().get("timeline", {}):
                if time.time() > end:
                    sys.exit("xdrive: line %d: no timeline item %s" % (n, a[0]))
                time.sleep(0.1)
            click(*geometry()["timeline"][a[0]])
            time.sleep(0.3)
        elif cmd == "check":
            r = geometry()["widgets"].get(a[0])
            if not r:
                sys.exit("xdrive: line %d: no widget %s" % (n, a[0]))
            click(r[0] + 9, r[1] + r[3] / 2)   # the box itself, at the left
            time.sleep(0.3)
        elif cmd == "lcheck":
            # Ticks row N of a list of tick boxes: the first row, down N, Space.
            r = geometry()["widgets"].get(a[0])
            if not r:
                sys.exit("xdrive: line %d: no widget %s" % (n, a[0]))
            click(r[0] + r[2] / 2, r[1] + 12)
            time.sleep(0.2)
            key("Home")
            for _ in range(int(a[1])):
                key("Down")
            key("space")
            time.sleep(0.3)
        elif cmd == "choose":
            click(*widget(a[0]))
            time.sleep(0.3)
            key("Home")
            for _ in range(int(a[1])):
                key("Down")
            key("Return")
            time.sleep(0.3)
        elif cmd == "sclick":
            click(*sketch_point(float(a[0]), float(a[1])))
        elif cmd == "sdclick":
            click(*sketch_point(float(a[0]), float(a[1])), 2)
            time.sleep(0.3)
        elif cmd == "smove":
            move(*sketch_point(float(a[0]), float(a[1])))
            time.sleep(0.15)
        elif cmd == "sdrag":
            p, q = sketch_point(float(a[0]), float(a[1])), sketch_point(float(a[2]), float(a[3]))
            drag(p[0], p[1], q[0], q[1])
        elif cmd == "spress":
            move(*sketch_point(float(a[0]), float(a[1])))
            button(True)
        elif cmd == "tup":
            button(False)
            time.sleep(0.3)
        elif cmd == "srelease":
            move(*sketch_point(float(a[0]), float(a[1])))
            button(False)
            time.sleep(0.2)
        elif cmd == "vdrag":
            p, q = canvas(float(a[0]), float(a[1])), canvas(float(a[2]), float(a[3]))
            drag(p[0], p[1], q[0], q[1])
        elif cmd == "wdrag":
            x, y = widget(a[0])
            drag(x, y, x + float(a[1]), y + float(a[2]))
        elif cmd == "trdrag":
            # Drags Move/Copy's triad handle N (0-2 arrows, 3-5 rings,
            # 6-8 plane squares) by dx dy pixels.
            end = time.time() + 5
            while "triad" not in geometry():
                if time.time() > end:
                    sys.exit("xdrive: line %d: no triad" % n)
                time.sleep(0.1)
            x, y = geometry()["triad"][int(a[0])]
            drag(x, y, x + float(a[1]), y + float(a[2]), steps=30)
        elif cmd in ("adrag", "a2drag"):
            name = "arrow" if cmd == "adrag" else "arrow2"
            end = time.time() + 5
            while name not in geometry():
                if time.time() > end:
                    sys.exit("xdrive: line %d: no drag arrow" % n)
                time.sleep(0.1)
            x, y = geometry()[name]
            drag(x, y, x + float(a[0]), y + float(a[1]), steps=30)
        elif cmd == "key":
            key(a[0])
        elif cmd == "type":
            type_text(rest)
        elif cmd == "shot":
            path = shot_path(a[0])
            with open(GEOM + ".shot", "w") as f:
                f.write(path)
            end = time.time() + 5
            while os.path.exists(GEOM + ".shot"):
                if time.time() > end:
                    sys.exit("xdrive: the app did not take the screenshot")
                time.sleep(0.1)
        elif cmd == "expect":
            if a[0] not in geometry()["widgets"]:
                sys.exit("xdrive: line %d: expected '%s' to be visible" % (n, a[0]))
        elif cmd == "expectbrowser":
            # The Browser shows an item with this text (`_` for a space).
            text = a[0].replace("_", " ")
            end = time.time() + 3
            while text not in geometry().get("browser", {}):
                if time.time() > end:
                    sys.exit("xdrive: line %d: no Browser item %r (has %s)" % (n, text, sorted(geometry().get("browser", {}))))
                time.sleep(0.1)
        elif cmd == "expectaxis":
            # A world axis (x, y or z) is at least N pixels long per 10 mm on
            # screen: the view is not looking along it.
            w = geometry()["world"]
            end = time.time() + 3
            while True:
                w = geometry()["world"]
                length = math.hypot(w[a[0]][0] - w["o"][0], w[a[0]][1] - w["o"][1])
                if length >= float(a[1]):
                    break
                if time.time() > end:
                    sys.exit("xdrive: line %d: the %s axis is %.1f px per 10 mm on screen, expected at least %s" % (n, a[0], length, a[1]))
                time.sleep(0.1)
        elif cmd == "expectheight":
            # A widget is at least N pixels tall (not squashed by its panel).
            r = geometry()["widgets"].get(a[0])
            if not r:
                sys.exit("xdrive: line %d: no widget %s" % (n, a[0]))
            if r[3] < int(a[1]):
                sys.exit("xdrive: line %d: %s is %d px tall, expected at least %s" % (n, a[0], r[3], a[1]))
        elif cmd == "expecttip":
            text = " ".join(a)
            end = time.time() + 4
            while geometry().get("tooltip", "") != text:
                if time.time() > end:
                    sys.exit("xdrive: line %d: tooltip %r, expected %r" % (n, geometry().get("tooltip", ""), text))
                time.sleep(0.1)
        elif cmd == "wmove":
            move(*world_point(float(a[0]), float(a[1]), float(a[2])))
        elif cmd == "differ":
            # Two screenshots of the canvas differ in at least N pixels.
            from PIL import Image, ImageChops
            g = geometry()
            vx, vy, vw, vh = g["viewport"]
            wx, wy = g["window"][0], g["window"][1]
            box = (vx - wx, vy - wy, vx - wx + vw, vy - wy + vh)
            im1 = Image.open(shot_path(a[0])).convert("RGB").crop(box)
            im2 = Image.open(shot_path(a[1])).convert("RGB").crop(box)
            diff = ImageChops.difference(im1, im2).convert("L").point(lambda v: 255 if v > 24 else 0)
            count = diff.histogram()[255]
            if count < int(a[2]):
                sys.exit("xdrive: line %d: %s and %s differ in %d pixels, expected %s or more" % (n, a[0], a[1], count, a[2]))
        elif cmd in ("cube", "cubedrag"):
            # The ViewCube: its centre sits 85 px in from the canvas's top
            # right corner. cube DX DY clicks there; cubedrag DX DY drags from
            # the centre by that much, slowly.
            vx, vy, vw, vh = geometry()["viewport"]
            cx, cy = vx + vw - 85, vy + 85
            if cmd == "cube":
                click(cx + float(a[0]), cy + float(a[1]))
            else:
                move(cx, cy)
                button(True)
                for i in range(1, 31):
                    move(cx + float(a[0]) * i / 30, cy + float(a[1]) * i / 30)
                    time.sleep(0.02)
                button(False)
            time.sleep(0.6)
        elif cmd == "expectaxisnot":
            w = geometry()["world"]
            o = w["o"]
            v = (w[a[0]][0] - o[0], w[a[0]][1] - o[1])
            length = math.hypot(*v) or 1
            if math.hypot(v[0] / length - float(a[1]), v[1] / length - float(a[2])) < 0.2:
                sys.exit("xdrive: line %d: axis %s still points %r" % (n, a[0], v))
        elif cmd in ("pstar", "pname"):
            # Change Parameters: click a parameter's star, or double-click its name.
            end = time.time() + 5
            while a[0] not in geometry().get("parameters", {}):
                if time.time() > end:
                    sys.exit("xdrive: line %d: no parameter row %s" % (n, a[0]))
                time.sleep(0.1)
            r = geometry()["parameters"][a[0]]
            if cmd == "pstar":
                click(r[0], r[1])
            else:
                click(r[2], r[3], 2)
            time.sleep(0.4)
        elif cmd == "expectrows":
            end = time.time() + 3
            while geometry().get("parameterRows") != int(a[0]):
                if time.time() > end:
                    sys.exit("xdrive: line %d: %r parameter rows showing, expected %s"
                             % (n, geometry().get("parameterRows"), a[0]))
                time.sleep(0.1)
        elif cmd == "expectaxis":
            # Where a world axis points on screen (unit dx dy, y down), or
            # "0 0": straight at the viewer. Waits out a camera move.
            want = (float(a[1]), float(a[2]))
            end = time.time() + 4
            while True:
                w = geometry()["world"]
                o = w["o"]
                vec = {k: (w[k][0] - o[0], w[k][1] - o[1]) for k in "xyz"}
                ref = max(math.hypot(*v) for v in vec.values())
                v = vec[a[0]]
                length = math.hypot(*v)
                if want == (0.0, 0.0):
                    ok = length < 0.05 * ref
                else:
                    ok = length > 0.5 * ref and math.hypot(v[0] / length - want[0], v[1] / length - want[1]) < 0.05
                if ok:
                    break
                if time.time() > end:
                    sys.exit("xdrive: line %d: axis %s on screen %r, expected %r" % (n, a[0], v, want))
                time.sleep(0.1)
        elif cmd == "expectnot":
            if a[0] in geometry()["widgets"]:
                sys.exit("xdrive: line %d: expected '%s' not to be visible" % (n, a[0]))
        else:
            sys.exit("xdrive: line %d: unknown command '%s'" % (n, cmd))
    print("xdrive: OK", flush=True)


try:
    main()
finally:
    open(GEOM + ".quit", "w").close()   # the app saves (--save-on-exit) and quits
