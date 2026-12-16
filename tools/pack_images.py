#!/usr/bin/env python3
"""Build indexed, compressed Z.A.T.O. artwork for later calculator integration.

Files are independently compressed so future code can seek directly to an
image. Transparent palette entries preserve 8-bit alpha. This is an intermediate
format and is not consumed by the current add-in.
"""
import argparse
import json
from pathlib import Path
import struct
import zlib
from PIL import Image

BASE=Path('data/files/images')
MAGIC=b'RNI1'
HEAD=struct.Struct('>4sII')

def encode(root):
    images=[];payload=bytearray()
    paths=sorted(p for p in root.rglob('*') if p.is_file() and p.suffix.lower() in ('.png','.jpg','.jpeg'))
    for path in paths:
        with Image.open(path) as opened:
            source=opened.convert('RGBA'); w,h=source.size
            image=source.resize((max(1,round(w*.3)),max(1,round(h*.3))),Image.Resampling.NEAREST)
        q=image.quantize(colors=256,method=Image.Quantize.FASTOCTREE,dither=Image.Dither.NONE)
        indices=q.tobytes(); decoded=q.convert('RGBA').tobytes();pal=bytearray(1024);seen=set()
        for i,index in enumerate(indices):
            if index not in seen:pal[index*4:index*4+4]=decoded[i*4:i*4+4];seen.add(index)
        raw=bytes(pal)+indices; compressed=zlib.compress(raw,9)
        images.append({'name':path.relative_to(root).as_posix(),'width':q.width,'height':q.height,
                       'source_width':w,'source_height':h,'offset':len(payload),'size':len(compressed),
                       'raw_size':len(raw),'crc32':zlib.crc32(raw)})
        payload.extend(compressed)
    directory=json.dumps(images,separators=(',',':'),ensure_ascii=False).encode('utf-8')
    return HEAD.pack(MAGIC,len(images),len(directory))+directory+payload

def read_index(blob):
    magic,count,dlen=HEAD.unpack_from(blob)
    if magic!=MAGIC or HEAD.size+dlen>len(blob):raise ValueError('Invalid image archive')
    entries=json.loads(blob[HEAD.size:HEAD.size+dlen]);data=HEAD.size+dlen
    if len(entries)!=count:raise ValueError('Image count mismatch')
    return entries,data

def decode(blob,entry,start):
    at=start+entry['offset'];end=at+entry['size']
    if at<start or end>len(blob):raise ValueError('Image outside archive')
    raw=zlib.decompress(blob[at:end])
    if len(raw)!=entry['raw_size'] or zlib.crc32(raw)!=entry['crc32']:raise ValueError('Image checksum mismatch')
    if len(raw)!=1024+entry['width']*entry['height']:raise ValueError('Image dimensions mismatch')
    return raw

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--root',type=Path,default=BASE);ap.add_argument('--output',type=Path,default=Path('generated/images.rni'));args=ap.parse_args()
    blob=encode(args.root);entries,start=read_index(blob)
    for entry in entries:decode(blob,entry,start)
    args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_bytes(blob)
    print(f'{len(entries)} images, {len(blob):,} bytes; every image decoded and checked: {args.output}')
if __name__=='__main__':main()
