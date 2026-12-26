"""Repack just the inference tensors from the pinned Resemblyzer wheel."""
from collections import OrderedDict
from hashlib import sha256
from importlib.metadata import distribution
import io
from pathlib import Path
import pickle
import struct
import numpy as np

class Reader(pickle.Unpickler):
    def find_class(self, module, name):
        return {("collections", "OrderedDict"): OrderedDict,
                ("torch", "FloatStorage"): "float",
                ("torch._utils", "_rebuild_tensor_v2"): lambda s,off,shape,strides,*a: (s[2],off,shape,strides)
                }[(module,name)]
    def persistent_load(self, value):
        return value

def main():
    pkg=distribution("Resemblyzer")
    raw=pkg.locate_file("resemblyzer/pretrained.pt").read_bytes()
    if sha256(raw).hexdigest()!="39373b86598fa3da9fcddee6142382efe09777e8d37dc9c0561f41f0070f134e":
        raise ValueError("Use Resemblyzer 0.1.4")
    stream=io.BytesIO(raw)
    _,_,_,meta,order=(Reader(stream).load() for _ in range(5))
    chunks={}
    for key in order:
        n,=struct.unpack("<Q",stream.read(8))
        chunks[key]=np.frombuffer(stream.read(n*4),"<f")
    out={}
    for name,(key,off,shape,strides) in meta["model_state"].items():
        if name.startswith(("lstm.","linear.")):
            array=chunks[key][off:off+int(np.prod(shape))].reshape(shape)
            assert array.strides==tuple(s*4 for s in strides)
            out[name]=array
    assert len(out)==14
    dest=Path(__file__).resolve().parents[1]/"home-assistant/custom_components/jamiryo_voice"
    np.savez(dest/"encoder.npz",**out)
    (dest/"LICENSE-Resemblyzer").write_text(pkg.read_text("LICENSE"),encoding="utf-8")
    print("Inference weights exported",len(out))

if __name__=="__main__":
    main()
