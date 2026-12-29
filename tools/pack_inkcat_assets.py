"""Pack Astra InkCat v2 artwork, no runtime Blender dependency."""
import argparse
from pathlib import Path
from PIL import Image
import json
parser=argparse.ArgumentParser()
parser.add_argument('source',type=Path,help='Extracted InkCat-Art-v2 package')
parser.add_argument('--variant',choices=['standard','outline'],default='outline')
args=parser.parse_args()
root=args.source
spec=json.loads((root/'sprite_spec.json').read_text())
assert spec['fps']==30 and spec['frame_size_px']==[440,420] and spec['origin_xy_px']==[220,354]
base=Path(__file__).resolve().parents[1]
out=base/'assets'
out.mkdir(exist_ok=True)
size=224; height=round(420*size/440); y=(size-height)//2; cols=6
for clip in ('walk_right','walk_left'):
    frames=spec['clips'][clip]['frame_count']
    assert frames==36 and spec['clips'][clip]['stride_px_per_cycle']==52
    atlas=Image.new('RGBA',(size*cols,size*(frames//cols)))
    src=root/'sprites'/args.variant/clip
    assert len(list(src.glob('*.png')))==frames
    first=Image.open(src/'000.png')
    assert first.tobytes()==Image.open(root/'checks'/'closure'/args.variant/(clip+'.png')).tobytes()
    for i in range(frames):
        im=Image.open(src/f'{i:03}.png')
        assert im.mode=='RGBA' and im.size==(440,420)
        im=im.resize((size,height),Image.Resampling.LANCZOS)
        p=Image.new('RGBA',(size,size))
        p.paste(im,(0,y))
        # Remove hidden RGB, preserving visible alpha.
        p.paste((0,0,0,0),(0,0,size,size),p.getchannel('A').point(lambda a:255 if a==0 else 0))
        bbox=p.getchannel('A').getbbox()
        assert bbox and bbox[0]>0 and bbox[1]>0 and bbox[2]<size and bbox[3]<size
        atlas.paste(p,((i%cols)*size,(i//cols)*size))
    atlas.save(out/f'{clip}.png',optimize=True)
    print(clip,atlas.size,(out/f'{clip}.png').stat().st_size)
im=Image.open(root/'sprites'/args.variant/'idle_sit'/'000.png').convert('RGBA')
im=im.crop(im.getchannel('A').getbbox())
im.thumbnail((214,214),Image.Resampling.LANCZOS)
ico=Image.new('RGBA',(256,256));ico.paste(im,((256-im.width)//2,(256-im.height)//2))
ico.save(out/'wizardcat.ico',sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])
