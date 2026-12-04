# Three separate blocks in a row (Body1, Body2, Body3).
import tsr
for i in range(3):
    tsr.run_command("tsr.primitive.box", length=2.0, width=2.0, height=1.0, x=3.0 * i)
