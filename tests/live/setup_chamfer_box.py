# A 20 mm cube with its top edge at x = 20 mm chamfered 10 mm (a slanted
# face whose end edges run along (1, 0, -1)), and an empty sketch 30 mm up.
import tsr
tsr.run_command("tsr.primitive.box", length=2.0, width=2.0, height=2.0)
tsr.run_command("tsr.feature.chamfer", edges="2,1,2", distance=1.0)
tsr.run_command("tsr.sketch.create", plane="XY", offset=3.0, data="{}")
