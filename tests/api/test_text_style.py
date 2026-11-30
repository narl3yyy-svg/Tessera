# Sketch text style: character spacing spreads the letters; bold makes them heavier.
import json
import tsr


def letters(extra, words="II", corner=None):
    tsr.new_document()
    text = {"p": 1, "text": words, "h": 2.0}
    text.update(extra)
    points = [[0, 0], [0, 0]]
    if corner:   # a text box from the point to this corner
        points.append(corner)
        text["corner"] = 2
    tsr.run_command("tsr.sketch.create", plane="XY", data=json.dumps(
        {"points": points, "entities": [], "texts": [text]}))
    tsr.run_command("tsr.feature.extrude", distance=0.5)
    boxes = []
    vol = 0
    for i in range(1, 40):
        try:
            boxes.append(tsr.bounding_box("Body%d" % i))
            vol += tsr.mass_properties("Body%d" % i)["volume"]
        except RuntimeError:
            pass
    xmin = min(lo[0] for lo, hi in boxes)
    xmax = max(hi[0] for lo, hi in boxes)
    if corner:
        return xmax - xmin, vol, max(hi[1] for lo, hi in boxes) - min(lo[1] for lo, hi in boxes)
    return xmax - xmin, vol


plain_w, plain_v = letters({})
wide_w, wide_v = letters({"spacing": 1.0})
assert abs(wide_w - plain_w - 1.0) < 1e-6, (plain_w, wide_w)      # one gap, 10 mm wider
assert abs(wide_v - plain_v) < 1e-9, (plain_v, wide_v)            # the same letters
bold_w, bold_v = letters({"bold": True})
assert bold_v > plain_v * 1.1, (plain_v, bold_v)                   # heavier strokes
data = json.loads(tsr.sketch_data("Sketch1"))
assert data["texts"][0].get("bold") is True, data["texts"]
# Spacing in a text box: as wide again by the gaps; in a narrow box the wider
# words wrap onto more lines.
box_plain = letters({}, corner=[30, 10])
box_wide = letters({"spacing": 1.0}, corner=[30, 10])
assert abs(box_wide[0] - box_plain[0] - 1.0) < 0.05, (box_plain, box_wide)
assert abs(box_wide[1] - box_plain[1]) < 1e-6
narrow_plain = letters({}, words="II II II", corner=[6, 10])
narrow_wide = letters({"spacing": 1.0}, words="II II II", corner=[6, 10])
assert narrow_wide[2] > narrow_plain[2] + 1.0, (narrow_plain, narrow_wide)   # another line
assert abs(narrow_wide[1] - narrow_plain[1]) < 1e-6
print("text style: OK")
