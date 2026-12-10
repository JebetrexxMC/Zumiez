import numpy as np, struct
from PIL import Image, ImageDraw, ImageFont
hm=open('/home/user/workspace/Zumiez/Game/assets/map/terrain.hm','rb').read(24)
MW,MH,MC,MX0,MZ0=struct.unpack('<iifff',hm[4:24])
d=open('/tmp/mapdump.bin','rb').read()
W,H,x0,z0,st,_=struct.unpack('<6f',d[:24]); W=int(W);H=int(H)
h=np.frombuffer(d[24:],dtype='<f4').reshape(H,W).astype(np.float64)
gy,gx=np.gradient(h,st)
L=np.array([-0.6,-0.7,0.9]);L/=np.linalg.norm(L)
sh=np.clip((-gx*L[0]-gy*L[1]+L[2])/np.sqrt(gx*gx+gy*gy+1),0,1)
sl=np.degrees(np.arctan(np.hypot(gx,gy)))
def lerp(a,b,t): t=np.clip(t,0,1)[...,None]; return a*(1-t)+b*t
grass=lerp(np.array([.30,.40,.20]),np.array([.48,.47,.30]),(h-20)/80)
c=lerp(grass,np.array([.52,.50,.46]),(sl-22)/12)
c=lerp(c,np.array([.20,.28,.16]),np.clip(((sl-4)/8),0,1)*np.clip((260-h)/40,0,1)*np.clip((h-8)/10,0,1)*0.75)   # taiga on slopes
c=lerp(c,np.array([.48,.46,.43]),(h-270)/60)
c=lerp(c,np.array([.93,.94,.96]),np.clip((h-420)/60,0,1)*np.clip((30-sl)/10,0,1))
c=lerp(c,np.array([.80,.72,.52]),(2.6-h)/1.2)
c=c*(0.45+0.75*sh[...,None])
sea=lerp(np.array([.28,.58,.66]),np.array([.04,.15,.30]),(-h)/30)
c=np.where((h<0)[...,None],sea,c)
img=Image.fromarray((np.clip(c,0,1)*255).astype(np.uint8))
dr=ImageDraw.Draw(img)
mx0=(MX0-x0)/st; mz0=(MZ0-z0)/st; mx1=mx0+(MW-1)*MC/st; mz1=mz0+(MH-1)*MC/st
for i in range(0,int(mx1-mx0),16): dr.line([(mx0+i,mz0),(min(mx0+i+8,mx1),mz0)],fill=(255,255,255),width=2); dr.line([(mx0+i,mz1),(min(mx0+i+8,mx1),mz1)],fill=(255,255,255),width=2)
for i in range(0,int(mz1-mz0),16): dr.line([(mx0,mz0+i),(mx0,min(mz0+i+8,mz1))],fill=(255,255,255),width=2); dr.line([(mx1,mz0+i),(mx1,min(mz0+i+8,mz1))],fill=(255,255,255),width=2)
sx=(0-x0)/st; sz=(0-z0)/st
dr.ellipse([sx-7,sz-7,sx+7,sz+7],fill=(230,40,40),outline=(255,255,255),width=2)
try: f=ImageFont.truetype('/home/user/workspace/Zumiez/Game/assets/fonts/Oswald.ttf',26); fs=ImageFont.truetype('/home/user/workspace/Zumiez/Game/assets/fonts/Oswald.ttf',18)
except: f=fs=None
dr.text((sx+12,sz-14),'SPAWN',fill=(255,255,255),font=f)
dr.text((mx0+8,mz0+6),'terrain-4904 (real elevation data)',fill=(255,255,255),font=fs)
dr.text((20,20),'ZUMIEZ 0.7.0 - CHUKOTKA COAST MAP (24.7 x 19.4 KM, RIVERS, ISLANDS, SNOW PEAKS)',fill=(255,255,255),font=f)
dr.text((20,54),'dashed box: terrain-4904 selection   dark green: taiga   white: snow above ~420 m   3 rivers',fill=(230,230,230),font=fs)
# scale bar 2 km
bx=20; by=H-40; dr.rectangle([bx,by,bx+2000/st,by+8],fill=(255,255,255)); dr.text((bx,by-26),'2 km',fill=(255,255,255),font=fs)
img.save('/tmp/map_preview.png'); print(img.size)
