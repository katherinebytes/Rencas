#!/usr/bin/env python3
"""Convert indexed image archive to a bounded-memory streaming RLE format."""
import argparse,json,struct,zlib
from pathlib import Path
import pack_images

HEAD=struct.Struct('>4sIII')
ENTRY=struct.Struct('>IIIHH') # path hash, payload offset, byte length, width, height

def hash_name(name):
    value=2166136261
    for b in name.encode('utf-8'):
        value=((value ^ b)*16777619)&0xffffffff
    return value

def encode_rle(pixels):
    out=bytearray();i=0
    while i<len(pixels):
        n=1
        while n<255 and i+n<len(pixels) and pixels[i+n]==pixels[i]:n+=1
        out.extend((n,pixels[i]));i+=n
    return bytes(out)

def pack(blob):
    assets,start=pack_images.read_index(blob);payload=bytearray(); table=[]; ids={}
    header_size=HEAD.size+len(assets)*ENTRY.size
    for e in assets:
        asset_id=hash_name(e['name'])
        if asset_id in ids:raise ValueError(f"Asset hash collision: {e['name']} and {ids[asset_id]}")
        ids[asset_id]=e['name']
        raw=pack_images.decode(blob,e,start); encoded=raw[:1024]+encode_rle(raw[1024:]);offset=header_size+len(payload)
        table.append(ENTRY.pack(asset_id,offset,len(encoded),e['width'],e['height']));payload.extend(encoded)
    return HEAD.pack(b'RNG2',2,len(assets),HEAD.size)+b''.join(table)+payload

def unpack(blob):
    magic,version,count,start=HEAD.unpack_from(blob)
    if magic!=b'RNG2' or version!=2 or start!=HEAD.size:raise ValueError('Invalid image archive')
    if start+count*ENTRY.size>len(blob):raise ValueError('Truncated index')
    decoded=[]
    for i in range(count):
        asset,off,size,w,h=ENTRY.unpack_from(blob,start+i*ENTRY.size)
        if off<start+count*ENTRY.size or off+size>len(blob) or size<1024:raise ValueError('Invalid asset range')
        palette=blob[off:off+1024];runs=blob[off+1024:off+size]
        if len(runs)%2:raise ValueError('Truncated run')
        pixels=bytearray()
        for n,c in zip(runs[::2],runs[1::2]):
            if n==0 or len(pixels)+n>w*h:raise ValueError('Invalid run')
            pixels.extend(bytes([c])*n)
        if len(pixels)!=w*h:raise ValueError('Truncated pixels')
        decoded.append((asset,w,h,palette+pixels))
    return decoded

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--source',type=Path,default=Path('generated/images.rni'));ap.add_argument('--output',type=Path,default=Path('generated/RNCIMG.DAT'));args=ap.parse_args()
    src=args.source.read_bytes();res=pack(src); entries,start=pack_images.read_index(src);decoded=unpack(res)
    for e,(asset,w,h,raw) in zip(entries,decoded):
        if asset!=hash_name(e['name']) or raw!=pack_images.decode(src,e,start):raise ValueError(f"Mismatch: {e['name']}")
    args.output.write_bytes(res)
    print(f'{len(decoded)} images, {len(res):,} bytes; every palette and pixel round-trip verified')
if __name__=='__main__':main()
