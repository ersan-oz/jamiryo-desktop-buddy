"""Run without a server, recordings, or a Home Assistant installation."""
from pathlib import Path
import importlib, json, sys, types
import numpy as np
root = Path(__file__).resolve().parents[1] / "home-assistant/custom_components/jamiryo_voice"
pkg = types.ModuleType("jamiryo_voice")
pkg.__path__ = [str(root)]
sys.modules["jamiryo_voice"] = pkg
for path in root.rglob("*.json"):
    json.loads(path.read_text("utf-8"))
for path in root.glob("*.py"):
    compile(path.read_bytes(),str(path),"exec")
Profiles = importlib.import_module("jamiryo_voice.profiles").Profiles
encoder = importlib.import_module("jamiryo_voice.encoder")
model = encoder.Encoder()
assert model.extract(bytes(96000),False) is None
assert model.extract(bytes(15),True) is None
p = Profiles({})
a,b,c,d,e,f = np.eye(6,256,dtype="f")
for person,variants in [(a,(c,d,e)),(b,(d,e,f))]:
    assert p.start(1,str(len(p.rows)))
    assert not p.start(2,"busy")
    assert p.process(1,None)["samples"]==0
    for i,off in enumerate(variants):
        v=encoder.unit(person+.1*off)
        assert p.process(1,v)["samples"]==i+1
        if i==0:
            assert p.process(1,v)["state"]=="repeat"
            assert p.process(1,f if person is a else c)["state"]=="inconsistent"
    assert not p.pending
assert p.mode(1)=="active" and p.mode(2)=="empty"
q=Profiles(json.loads(json.dumps(p.rows)))
one=q.process(1,a)["speaker"]
two=q.process(1,b)["speaker"]
assert one and two and one!=two
assert not q.process(1,c)["speaker"] and not q.process(2,a)["speaker"]
assert not q.process(1,encoder.unit(a+b))["speaker"]
assert q.start(1,"test")
assert q.process(1,a)["state"]=="duplicate"
q.pending["end"]=0
assert q.mode(1)=="active" and q.last=="expired"
assert len(q.rows)==2
print("PASS: model, silence, registration, duplicates, expiration, reload, two profiles and home separation")
