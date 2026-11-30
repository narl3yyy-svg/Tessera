# Sketch text style: character spacing spreads the letters; bold makes them heavier.
import json
import tsr


def letters(extra):
    tsr.new_document()
    text = {"p": 1, "text": "II", "h": 2.0}
    text.update(extra)
    tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(
        {"points": [[0, 0], [0, 0]], "entities": [], "texts": [text]}))
    tsr.run_command("tsr.feature.extrude", distance=0.5)
    boxes = []
    vol = 0
    for i in range(1, 5):
        try:
            boxes.append(tsr.bounding_box("Body%d" % i))
            vol += tsr.mass_properties("Body%d" % i)["volume"]
        except RuntimeError:
            pass
    xmin = min(lo[0] for lo, hi in boxes)
    xmax = max(hi[0] for lo, hi in boxes)
    return xmax - xmin, vol


plain_w, plain_v = letters({})
wide_w, wide_v = letters({"spacing": 1.0})
assert abs(wide_w - plain_w - 1.0) < 1e-6, (plain_w, wide_w)      # one gap, 10 mm wider
assert abs(wide_v - plain_v) < 1e-9, (plain_v, wide_v)            # the same letters
bold_w, bold_v = letters({"bold": True})
assert bold_v > plain_v * 1.1, (plain_v, bold_v)                   # heavier strokes
data = json.loads(tsr.sketch_data("Sketch1"))
assert data["texts"][0].get("bold") is True, data["texts"]
print("text style: OK")
