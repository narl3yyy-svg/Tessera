# A 2 cm cube whose right side is split at mid-height (z = 1 cm): the cut is
# the parting line.
import tsr
tsr.run_command("tsr.primitive.box", length=2.0, width=2.0, height=2.0)
tsr.run_command("tsr.construct.offsetPlane", plane="XY", distance=1.0)
tsr.run_command("tsr.feature.splitFace", body="Body1", faces="2,1,1.5", plane="Plane1")
