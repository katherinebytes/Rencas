#!/usr/bin/env python3
"""Pack visual scene changes and pauses between story interactions."""
import argparse,json,re,struct
from pathlib import Path
from pack_frames import state_bytes
HEAD=struct.Struct('>4sII')
ENTRY=struct.Struct('>II')
STEP=struct.Struct('>BBIH') # kind, transition/flags, milliseconds, scene length
TRANSITIONS={'none':0,'dissolve':1,'fade':2,'vpunch':3,'hpunch':4,'ease':5,
             'easeinleft':6,'easeinright':7,'easeoutleft':8,'easeoutright':9}

def transition(value):
    if value in TRANSITIONS:return TRANSITIONS[value], {'none':0,'fade':1000,'vpunch':275,'hpunch':275}.get(value,500)
    m=re.fullmatch(r'Dissolve\s*\(\s*([0-9.]+)\s*\)',value)
    if m:return 1,round(float(m.group(1))*1000)
    m=re.fullmatch(r'Pause\s*\(\s*([0-9.]+)\s*\)',value)
    if m:return 10,round(float(m.group(1))*1000)
    raise ValueError(f'Unsupported transition: {value}')

def encode_steps(steps):
    out=bytearray(struct.pack('>H',len(steps)))
    for item in steps:
        if item['kind']=='scene':
            code,ms=transition(item['transition']);payload=state_bytes(item)
            if len(payload)>65535:raise ValueError('Timeline scene too large')
            out.extend(STEP.pack(0,code,ms,len(payload)));out.extend(payload)
        elif item['kind']=='pause':out.extend(STEP.pack(1,int(item['hard']),item['milliseconds'],0))
        else:raise ValueError(f'Unknown step {item}')
    return bytes(out)

def pack(data):
    records=[encode_steps(f['before']) for f in data['frames']]+[encode_steps(data['trailing'])]
    pos=HEAD.size+len(records)*ENTRY.size;index=[]
    for b in records:index.append(ENTRY.pack(pos,len(b)));pos+=len(b)
    return HEAD.pack(b'RNL1',1,len(records))+b''.join(index)+b''.join(records)

def unpack(blob):
    magic,version,count=HEAD.unpack_from(blob)
    if magic!=b'RNL1' or version!=1 or HEAD.size+count*ENTRY.size>len(blob):raise ValueError('Invalid timeline header')
    records=[]
    for i in range(count):
        off,size=ENTRY.unpack_from(blob,HEAD.size+i*ENTRY.size)
        if off<HEAD.size+count*ENTRY.size or off+size>len(blob) or size<2:raise ValueError('Invalid timeline range')
        record=blob[off:off+size];steps=struct.unpack_from('>H',record)[0];p=2
        for _ in range(steps):
            if p+STEP.size>len(record):raise ValueError('Truncated timeline step')
            kind,flags,ms,n=STEP.unpack_from(record,p);p+=STEP.size
            if kind>1 or p+n>len(record) or (kind==1 and n):raise ValueError('Invalid timeline step')
            p+=n
        if p!=len(record):raise ValueError('Unexpected timeline bytes')
        records.append(record)
    return records

def main():
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,default=Path('generated/scene-snapshots.json'));p.add_argument('--output',type=Path,default=Path('generated/RNCTIM.DAT'));a=p.parse_args()
    data=json.loads(a.source.read_text());blob=pack(data);records=unpack(blob)
    expected=[encode_steps(f['before']) for f in data['frames']]+[encode_steps(data['trailing'])]
    if records!=expected:raise ValueError('Timeline round-trip mismatch')
    a.output.write_bytes(blob);print(f'{len(records)} timelines, {len(blob):,} bytes, {max(map(len,records))} byte largest record')
if __name__=='__main__':main()
