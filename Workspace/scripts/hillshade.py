import numpy as np, sys; from PIL import Image
h=np.load('/tmp/map_h.npy'); gy,gx=np.gradient(h,20)
L=np.array([-1,-1,1.2]); L/=np.linalg.norm(L)
n=np.dstack([-gx,-gy,np.ones_like(h)]); n/=np.linalg.norm(n,axis=2,keepdims=True)
sh=np.clip((n*L).sum(2),0,1)
c=np.where((h>0)[...,None], np.dstack([0.35+h/600,0.45+h/900,0.25+h/700])*sh[...,None], np.array([0.1,0.2,0.35]))
Image.fromarray((np.clip(c,0,1)*255).astype(np.uint8)).save(sys.argv[1])
s=np.degrees(np.arctan(np.hypot(gx,gy))); land=h>2; print('flat<3',(s[land]<3).mean(), np.percentile(h[land],[1,50,90,99]))
