import struct, numpy as np
def load(path):
    d=open(path,'rb').read()
    assert d[:8]==b'RTM_0101', d[:8]
    disp=struct.unpack_from('<3f',d,8); nf,nb=struct.unpack_from('<2i',d,20); o=28
    names=[]
    for i in range(nb): names.append(d[o:o+32].split(b'\0')[0].decode().lower()); o+=32
    phases=[]; M=np.zeros((nf,nb,4,3),np.float32)
    for f in range(nf):
        phases.append(struct.unpack_from('<f',d,o)[0]); o+=4
        for b in range(nb):
            nm=d[o:o+32].split(b'\0')[0].decode().lower(); o+=32
            k=names.index(nm)
            M[f,k]=np.array(struct.unpack_from('<12f',d,o)).reshape(4,3); o+=48
    return dict(disp=disp,names=names,phases=np.array(phases),M=M)
