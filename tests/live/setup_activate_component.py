# Two components: Base (a plate) and Arm (a block beside it).
import tsr
tsr.run_command("tsr.primitive.box", length=2.0, width=2.0, height=0.5)
tsr.run_command("tsr.assemble.newComponent", name="Base", bodies="Body1")
tsr.run_command("tsr.primitive.box", length=0.5, width=0.5, height=1.5, x=2.5)
tsr.run_command("tsr.assemble.newComponent", name="Arm", bodies="Body2")
