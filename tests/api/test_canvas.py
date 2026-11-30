# Canvas: a reference image on a plane, kept in the design (undo, save).
import os
import struct
import tempfile
import zlib
import tsr


def png(path, w=8, h=4):
    raw = b"".join(b"\x00" + bytes([255, 0, 0] * w) for _ in range(h))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


d = tempfile.mkdtemp()
img = os.path.join(d, "ref.png")
png(img)
name = tsr.insert_canvas(img, plane="XZ", width=12.0, x=1.0, y=2.0, opacity=0.4)
assert name == "Canvas1"
c = tsr.canvases()[0]
assert c["plane"] == "XZ" and c["width"] == 12.0 and c["image_size"] > 40, c
tsr.update_canvas("Canvas1", width=6.0, angle=0.5, flip=True)
c = tsr.canvases()[0]
assert c["width"] == 6.0 and c["angle"] == 0.5 and c["flip"] and c["image_size"] > 40, c
tsr.undo()
assert tsr.canvases()[0]["width"] == 12.0
path = os.path.join(d, "canvas.tsr")
tsr.save(path)
tsr.new_document()
assert tsr.canvases() == []
tsr.open(path)
assert tsr.canvases()[0]["image_size"] == c["image_size"]
tsr.remove_canvas("Canvas1")
assert tsr.canvases() == []
for bad in (lambda: tsr.insert_canvas(img, plane="NoSuchPlane"), lambda: tsr.update_canvas("Canvas9", width=1.0),
            lambda: tsr.insert_canvas(img, width=0.0)):
    try:
        bad()
        raise AssertionError("accepted")
    except RuntimeError:
        pass
print("canvas: OK")
