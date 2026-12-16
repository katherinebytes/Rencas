#!/usr/bin/env python3
"""Pack original images as independent zlib streams of RGB565(+alpha)."""
import argparse,struct,zlib
from pathlib import Path
from PIL import Image,ImageFilter
import numpy as np
import pack_images
from pack_runtime_images import hash_name,HEAD,ENTRY

ZOOM_ASSETS=('images/bgs/inej2.png','images/bgs/inej3.png','images/bgs/inej4.png','images/cgs/doit.png')
TILED_ANIMATION_ASSETS=('images/bgs/inej.png','images/bgs/inejb1.png','images/bgs/inejb2.png','images/bgs/inejb3.png')

def target_size(entry):
 name=entry['name']
 if name.startswith('@zoom/'):
  factor=5 if name.endswith('/inej4.png') else 4
  return (entry['width']*factor//2,entry['height']*factor//2)
 if name.startswith('images/sprites/asya/side as '):return (84,84)
 return (entry['width'],entry['height'])

def prepare_image(image,entry):
 """Resize from original art, preserving alpha while clarifying character lines."""
 im=image.convert('RGBA').resize(target_size(entry),Image.Resampling.LANCZOS)
 name=entry['name']
 if name.startswith('images/sprites/') and not name.startswith('images/sprites/snow/'):
  alpha=im.getchannel('A')
  im=im.convert('RGB').filter(ImageFilter.UnsharpMask(radius=0.6,percent=40,threshold=2)).convert('RGBA')
  im.putalpha(alpha)
 return im

def pack(source,root):
 entries,_=pack_images.read_index(source);extras=[dict(e,name='@zoom/'+e['name']) for e in entries if e['name'] in ZOOM_ASSETS]
 if len(extras)!=len(ZOOM_ASSETS):raise ValueError('Missing high-resolution zoom source')
 entries+=extras;payload=bytearray();table=[];ids=set()
 for entry in entries:
  asset=hash_name(entry['name'])
  if asset in ids:raise ValueError('Image hash collision')
  ids.add(asset)
  w,h=target_size(entry)
  with Image.open(root/entry['name'].removeprefix('@zoom/')) as im:rgba=np.asarray(prepare_image(im,entry))
  r=rgba[:,:,0].astype('uint16');g=rgba[:,:,1].astype('uint16');b=rgba[:,:,2].astype('uint16')
  v=((r>>3)<<11)|((g>>2)<<5)|(b>>3);opaque=bool(np.all(rgba[:,:,3]==255))
  a=np.empty((h,w,2 if opaque else 3),dtype='uint8');a[:,:,0]=v>>8;a[:,:,1]=v&255
  if not opaque:a[:,:,2]=rgba[:,:,3]
  raw=a.tobytes()
  if entry['name'].startswith('@zoom/') or entry['name'] in TILED_ANIMATION_ASSETS:
   # Independently compressed 64px tiles allow the renderer to skip the
   # off-screen majority of a large zoom without sacrificing any pixels.
   tile=64;cols=(w+tile-1)//tile;rows=(h+tile-1)//tile;chunks=[]
   for ty in range(rows):
    for tx in range(cols):
     pixels=a[ty*tile:min(h,(ty+1)*tile),tx*tile:min(w,(tx+1)*tile)]
     block=pixels.tobytes();compressed=b'' if not opaque and not np.any(pixels[:,:,2]) else zlib.compress(block,6)
     if compressed and zlib.decompress(compressed)!=block:raise ValueError('Failed tile roundtrip: '+entry['name'])
     chunks.append(compressed)
   pos=4+8*len(chunks);directory=bytearray()
   for chunk in chunks:directory.extend(struct.pack('>II',pos,len(chunk)));pos+=len(chunk)
   data=bytes([2 if opaque else 3,tile,cols,rows])+directory+b''.join(chunks)
  else:
   compressed=zlib.compress(raw,6)
   if zlib.decompress(compressed)!=raw:raise ValueError('Failed image roundtrip: '+entry['name'])
   data=bytes([0 if opaque else 1])+compressed
  offset=HEAD.size+len(entries)*ENTRY.size+len(payload)
  table.append(ENTRY.pack(asset,offset,len(data),w,h));payload.extend(data)
 return HEAD.pack(b'RNG3',3,len(entries),HEAD.size)+b''.join(table)+payload

def main():
 p=argparse.ArgumentParser();p.add_argument('--source',type=Path,default=Path('generated/images.rni'));p.add_argument('--root',type=Path,default=pack_images.BASE);p.add_argument('--output',type=Path,default=Path('generated/RNCIMG-HQ.DAT'));a=p.parse_args()
 data=pack(a.source.read_bytes(),a.root);a.output.write_bytes(data)
 pairs=','.join('{%du,%du,%du}'%(hash_name(n),hash_name('@zoom/'+n),5 if n.endswith('/inej4.png') else 4) for n in ZOOM_ASSETS)
 Path('generated/zoom_assets.h').write_text('static const uint32_t zoom_assets[][3]={'+pairs+'};\n')
 print(f'Wrote {len(data):,} bytes to {a.output}; all image streams round-tripped')
if __name__=='__main__':main()
