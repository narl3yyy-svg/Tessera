# A 100 mm wide canvas on XY (an 8 x 4 red image) and a box to frame the view.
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


img = os.path.join(tempfile.mkdtemp(), "ref.png")
png(img)
tsr.run_command("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=-6.0, y=-6.0)
tsr.insert_canvas(img, plane="XY", width=10.0)
