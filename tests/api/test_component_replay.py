# New Component with no bodies is an empty component (also in an empty
# design); what is built with it active stays in it through replays, and the
# history script builds it there again.
import tsr

cmd = tsr.run_command


def comps():
    return sorted((c["name"], tuple(c["bodies"])) for c in tsr.components())


cmd("tsr.assemble.newComponent", name="Arm")
assert comps() == [("Arm", ())], comps()
tsr.activate_component("Arm")
cmd("tsr.primitive.box", length=2.0, width=1.0, height=1.0)
cmd("tsr.feature.fillet", edges="0,0,0.5", radius=0.2)
tsr.activate_component("")
cmd("tsr.primitive.box", length=1.0, width=1.0, height=1.0, x=5.0)
# With bodies in the design and none picked: still empty.
cmd("tsr.assemble.newComponent", name="Spare")
want = [("Arm", ("Body1",)), ("Spare", ())]
assert comps() == want, comps()

arm = tsr.features()[0]["id"]
tsr.suppress_feature(arm, True)
assert comps() == [("Spare", ())], comps()
tsr.suppress_feature(arm, False)
assert comps() == want, comps()

tsr.delete_feature(arm)
tsr.undo()
assert comps() == want, comps()

tsr.compute_all()
assert comps() == want, comps()

script = tsr.history_script()
assert 'tsr.activate_component("Arm")' in script, script
tsr.new_document()
exec(script, {"__name__": "replay"})
assert comps() == want, comps()
assert tsr.active_component() == ""
assert all(f["error"] == "" for f in tsr.features()), tsr.features()
print("ok")
