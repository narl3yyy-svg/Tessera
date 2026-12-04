# Three components for the drawing's parts list: a plate, and two blocks that
# are the same part (one turned a quarter turn): one row, quantity 2.
import tsr
cmd = tsr.run_command
cmd("tsr.primitive.box", length=6.0, width=4.0, height=1.0)
cmd("tsr.primitive.box", length=1.0, width=2.0, height=3.0, x=0.5, y=1.0, z=1.0)
cmd("tsr.primitive.box", length=2.0, width=1.0, height=3.0, x=3.5, y=1.5, z=1.0)
cmd("tsr.assemble.newComponent", name="Plate", bodies="Body1")
cmd("tsr.assemble.newComponent", name="Block", bodies="Body2")
cmd("tsr.assemble.newComponent", name="Block2", bodies="Body3")
tsr.set_material("Body1", "Aluminum")
tsr.set_material("Body2", "Steel")
tsr.set_material("Body3", "Steel")
