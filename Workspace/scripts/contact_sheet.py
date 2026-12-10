import sys
from PIL import Image
k=sys.argv[1]
ims=[Image.open(f'/tmp/za_{k}_{v}_{i}.png').crop((500,60,1100,700)).resize((300,320)) for v in (0,1,2) for i in (0,2,4)]
out=Image.new('RGB',(900,960))
for j,im in enumerate(ims): out.paste(im,((j%3)*300,(j//3)*320))
out.save(f'/tmp/sheet_{k}.png')
