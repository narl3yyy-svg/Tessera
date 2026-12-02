# Two components (a plate and a block on it) for the drawing's parts list.
import tsr
cmd = tsr.run_command
cmd("tsr.primitive.box", length=4.0, width=4.0, height=1.0)
cmd("tsr.primitive.box", length=1.0, width=2.0, height=3.0, x=1.5, y=1.0, z=1.0)
cmd("tsr.assemble.newComponent", name="Plate", bodies="Body1")
cmd("tsr.assemble.newComponent", name="Block", bodies="Body2")
tsr.set_material("Body1", "Aluminum")
tsr.set_material("Body2", "Steel")
