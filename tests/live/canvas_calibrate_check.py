import tsr
c = tsr.canvases()[0]
# Real clicks land on whole pixels: within 2 %.
assert abs(c["width"] - 20.0) < 0.4, c
assert abs(c["x"] + 1.0) < 0.1, c
print("live canvas calibration: OK")
