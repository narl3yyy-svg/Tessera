# A 40 x 30 x 10 mm plate with a round boss (10 mm across, 5 mm tall) at (30, 15).
import tsr
tsr.run_command("tsr.primitive.box", length=4.0, width=3.0, height=1.0)
tsr.run_command("tsr.primitive.cylinder", diameter=1.0, height=0.5, x=3.0, y=1.5, z=1.0, operation="Join", target="Body1")
