# Textured appearances: an image laid over a body's faces, kept in the design,
# one undo step; an empty path takes it off.
import os
import struct
import tempfile
import zlib
import tsr


def png(path, w=4, h=4):
    # A small red / white checker, written by hand (no imaging library needed).
    rows = b""
    for y in range(h):
        rows += b"\0" + b"".join(b"\xff\x00\x00" if (x + y) % 2 else b"\xff\xff\xff" for x in range(w))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


tmp = tempfile.mkdtemp()
image = os.path.join(tmp, "checker.png")
png(image)
tsr.run_command("tsr.primitive.box", length=2.0, width=2.0, height=2.0)
assert tsr.textures() == {}
tsr.set_texture("Body1", image, repeat=4)
t = tsr.textures()
assert set(t) == {"Body1"} and t["Body1"][0] > 50 and t["Body1"][1] == 4, t
# Kept with the design.
path = os.path.join(tmp, "textured.tsr")
tsr.save(path)
tsr.new_document()
assert tsr.textures() == {}
tsr.open(path)
assert tsr.textures()["Body1"][1] == 4
# One undo step each way; an empty path takes it off.
tsr.set_texture("Body1", "")
assert tsr.textures() == {}
tsr.undo()
assert "Body1" in tsr.textures()
for bad in (("Body9", image, 1.0), ("Body1", image, 0.0)):
    try:
        tsr.set_texture(*bad)
        raise AssertionError("accepted %r" % (bad,))
    except RuntimeError:
        pass
print("textures: OK")
