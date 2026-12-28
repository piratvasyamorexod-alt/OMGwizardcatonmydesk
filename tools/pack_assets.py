from pathlib import Path
from PIL import Image
import json
base=Path(__file__).resolve().parents[1]
src=base/'rendered'; out=base/'assets'
out.mkdir(exist_ok=True)
size=224;cols=6
groups={'walk_right':range(235,271),'walk_left':range(290,326),'turn':range(272,290)}
for name,nums in groups.items():
 nums=list(nums);rows=(len(nums)+cols-1)//cols
 atlas=Image.new('RGBA',(size*cols,size*rows))
 boxes=[]
 for j,f in enumerate(nums):
  im=Image.open(src/f'frame_{f:04d}.png').convert('RGBA').resize((size,size),Image.Resampling.LANCZOS)
  # Remove invisible RGB values to compress transparent regions without changing appearance.
  im.paste((0,0,0,0),(0,0,size,size),im.getchannel('A').point(lambda a:255 if a==0 else 0))
  bb=im.getchannel('A').getbbox()
  assert bb and all(v>0 for v in bb[:2]) and bb[2]<size and bb[3]<size
  boxes.append(bb)
  atlas.paste(im,((j%cols)*size,(j//cols)*size))
 atlas.save(out/f'{name}.png',optimize=True)
 print(name,len(nums),atlas.size,(out/f'{name}.png').stat().st_size, 'bottom',max(b[3] for b in boxes))
# native app icon, rendered (not generated or unrelated stock icon)
im=Image.open(src/'frame_0279.png').convert('RGBA')
bb=im.getchannel('A').getbbox();im=im.crop(bb);im.thumbnail((214,214),Image.Resampling.LANCZOS)
ico=Image.new('RGBA',(256,256));ico.paste(im,((256-im.width)//2,(256-im.height)//2))
ico.save(out/'wizardcat.ico',sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])
