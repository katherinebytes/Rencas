#!/usr/bin/env python3
"""Package story snapshots, layer effects and transform data for playback.

The timeline pack separately stores scene changes, transitions and pauses.
"""
import argparse,json,struct
from pathlib import Path
from pack_dialogue import SPEAKERS
from pack_runtime_images import hash_name

HEAD=struct.Struct('>4sIIII')
ENTRY=struct.Struct('>II')
FRAME=struct.Struct('>IIIHBB') # state, side ID, NVL start, UTF8 length, speaker, interact
LAYER=struct.Struct('>IBBH') # asset ID, kind, position, overlay UTF8 bytes

def transform_bytes(layer,position):
    t=layer.get('transform')
    if not t:return b''
    start=float(t.get('zoom',1));end=float(t.get('zoom_to',start));duration=float(t.get('duration',0))
    anchor=t.get('anchor',(0.5,1.0));pos=t.get('pos',((0.25 if position==1 else 0.75 if position==2 else 0.5),1.0))
    if 'yalign' in t:anchor=(anchor[0],float(t['yalign']));pos=(pos[0],float(t['yalign']))
    if len(anchor)!=2 or len(pos)!=2:raise ValueError('Unsupported transform coordinates')
    fixed=lambda v:max(0,min(65535,round(float(v)*256)))
    flags=(1 if float(t.get('xzoom',1))<0 else 0)|(2 if t.get('shake') else 0)|(4 if t.get('warper')=='easein' else 0)
    return struct.pack('>HHHHHHHBB',fixed(start),fixed(end),min(65535,round(duration*128)),fixed(anchor[0]),fixed(anchor[1]),fixed(pos[0]),fixed(pos[1]),flags,0)

def state_bytes(frame):
    layers=frame['layers'];out=bytearray(struct.pack('>BBB',int(frame['nvl']),int(frame['window']),len(layers)))
    if len(layers)>255:raise ValueError('Too many layers')
    for layer in layers:
        position=1 if 'left' in layer['at'] else 2 if 'right' in layer['at'] else 3 if 'date' in layer['at'] else 0
        if 'animation' in layer:kind=3;asset=hash_name(layer['animation']);text=b''
        elif 'path' in layer:kind=0;asset=hash_name(layer['path']);text=b''
        elif 'particle' in layer:
            kind=1;asset=hash_name(layer['name'])
            mode={'normal':0,'multiply':1,'add':2}.get(layer.get('blend','normal'))
            if mode is None:raise ValueError('Unsupported particle blend mode')
            text=bytes((mode,)) if mode else b''
        elif 'overlay' in layer:kind=2;asset=0;text=layer['overlay'].encode('utf-8')
        else:raise ValueError('Unknown scene layer')
        if kind in (0,3):
            mode={'normal':0,'multiply':1,'add':2}.get(layer.get('blend','normal'))
            if mode is None:raise ValueError('Unsupported blend mode')
            text=bytes((mode,max(0,min(255,round(layer.get('alpha',1)*255)))))+transform_bytes(layer,position)
        if len(text)>65535:raise ValueError('Overlay too long')
        out.extend(LAYER.pack(asset,kind,position,len(text)));out.extend(text)
    return bytes(out)

def pack(data):
    states=[];state_ids={};frames=[]
    for frame in data['frames']:
        state=state_bytes(frame)
        if state not in state_ids:state_ids[state]=len(states);states.append(state)
        text=frame['text'].encode('utf-8');who=frame['who'] or ''
        if who not in SPEAKERS or len(text)>65535:raise ValueError('Unsupported dialogue')
        side=hash_name(frame['side']) if frame['side'] else 0
        frames.append(FRAME.pack(state_ids[state],side,frame['nvl_start'] if frame['nvl_start'] is not None else 0xffffffff,len(text),SPEAKERS.index(who),(int(bool(frame['interact'])) | (2 if frame.get('standalone') else 0) | (4 if frame.get('style')=='centered' else 0)))+text)
    offset=HEAD.size+(len(states)+len(frames))*ENTRY.size;index=[]
    for item in [*states,*frames]:index.append(ENTRY.pack(offset,len(item)));offset+=len(item)
    return HEAD.pack(b'RNF1',1,len(states),len(frames),HEAD.size)+b''.join(index)+b''.join(states)+b''.join(frames)

def unpack(blob):
    magic,version,states,frames,start=HEAD.unpack_from(blob)
    if magic!=b'RNF1' or version!=1 or start!=HEAD.size:raise ValueError('Invalid frame archive')
    data_start=start+(states+frames)*ENTRY.size
    if data_start>len(blob):raise ValueError('Truncated frame index')
    out=[]
    for i in range(states+frames):
        off,size=ENTRY.unpack_from(blob,start+i*ENTRY.size)
        if off<data_start or off+size>len(blob):raise ValueError('Invalid frame range')
        out.append(blob[off:off+size])
    return out[:states],out[states:]

def main():
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,default=Path('generated/scene-snapshots.json'));p.add_argument('--output',type=Path,default=Path('generated/RNCFRM.DAT'));a=p.parse_args()
    data=json.loads(a.source.read_text());blob=pack(data);states,frames=unpack(blob)
    for source,record in zip(data['frames'],frames):
        state,side,nvl_start,n,who,interact=FRAME.unpack_from(record)
        if record[FRAME.size:].decode('utf-8')!=source['text'] or n!=len(record)-FRAME.size or states[state]!=state_bytes(source):raise ValueError('Frame failed round-trip')
    a.output.write_bytes(blob);Path('generated/story_config.h').write_text(f'#define RENCAS_FRAME_COUNT {len(frames)}u\n');print(f'{len(frames)} dialogue frames, {len(states)} scene states, {len(blob):,} bytes; verified')
if __name__=='__main__':main()
