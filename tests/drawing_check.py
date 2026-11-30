# Checks what `tessera --drawing PREFIX` wrote: a PDF page, a DXF with the
# drawing's layers and geometry, and a picture.
import os
import sys

prefix = sys.argv[1]
pdf = open(prefix + ".pdf", "rb").read()
assert pdf.startswith(b"%PDF") and len(pdf) > 2000, len(pdf)
# Two sheets: a page each.
pages = pdf.count(b"/Type /Page\n") + pdf.count(b"/Type /Page ") + pdf.count(b"/Type /Page/") + pdf.count(b"/Type/Page\n") + pdf.count(b"/Type/Page/")
assert pages == 2 or b"/Count 2" in pdf, pages
dxf = open(prefix + ".dxf").read().split("\n")
assert dxf[-2:] == ["EOF", ""] or dxf[-1] == "EOF", dxf[-3:]
pairs = list(zip(dxf[0::2], dxf[1::2]))
entities = [v for c, v in pairs if c == "0"]
layers = {v for c, v in pairs if c == "8"}
assert entities.count("LINE") > 20, entities.count("LINE")
assert "TEXT" in entities, entities
assert "BREAK ALL SHARP EDGES" in [v for c, v in pairs if c == "1"], "note missing"
assert any(v.endswith("%%p0.1") for c, v in pairs if c == "1"), "tolerance missing (as DXF's %%p)"
texts = [v for c, v in pairs if c == "1"]
assert "+0.1" in texts and "-0.05" in texts, "stacked limit tolerance missing"
assert {"VISIBLE", "DIM", "FRAME", "TEXT", "HATCH", "CUTLINE", "CENTER"} <= layers, layers
assert sum(1 for c, v in zip(pairs, pairs[1:]) if c == ("0", "LINE") and v == ("8", "HATCH")) > 5
assert os.path.getsize(prefix + ".png") > 5000
print("drawing: OK", entities.count("LINE"), "lines,", entities.count("CIRCLE") + entities.count("ARC"), "arcs/circles")
