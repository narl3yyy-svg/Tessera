# Checks what `tessera --drawing PREFIX` wrote: a PDF page, a DXF with the
# drawing's layers and geometry, and a picture.
import os
import sys

prefix = sys.argv[1]
pdf = open(prefix + ".pdf", "rb").read()
assert pdf.startswith(b"%PDF") and len(pdf) > 2000, len(pdf)
dxf = open(prefix + ".dxf").read().split("\n")
assert dxf[-2:] == ["EOF", ""] or dxf[-1] == "EOF", dxf[-3:]
pairs = list(zip(dxf[0::2], dxf[1::2]))
entities = [v for c, v in pairs if c == "0"]
layers = {v for c, v in pairs if c == "8"}
assert entities.count("LINE") > 20, entities.count("LINE")
assert "TEXT" in entities, entities
assert {"VISIBLE", "DIM", "FRAME", "TEXT"} <= layers, layers
assert os.path.getsize(prefix + ".png") > 5000
print("drawing: OK", entities.count("LINE"), "lines,", entities.count("CIRCLE") + entities.count("ARC"), "arcs/circles")
