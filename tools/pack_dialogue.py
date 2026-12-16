#!/usr/bin/env python3
"""Index all original dialogue for bounded-memory, random-access reading.

This is a development artifact; it does not implement visual events or timing.
"""
import argparse,json,struct
from pathlib import Path

HEAD=struct.Struct('>4sII')
ENTRY=struct.Struct('>II')
RECORD=struct.Struct('>BBH') # speaker index, flags, UTF-8 byte length
SPEAKERS=['','extend','tc','a','c','cb','cc','cd','g','centered','q','m','i','n','d','mm','bb','tt','aa','lb','k','w','mc','l','t','up','ud']

def pack(doc):
    records=[]
    for chapter in doc['chapters']:
        for event in chapter['events']:
            if event['kind']!='Say':continue
            speaker=event['who'] or ''
            if speaker not in SPEAKERS:raise ValueError(f'Unknown speaker: {speaker}')
            raw=event['text'].encode('utf-8')
            if len(raw)>65535:raise ValueError('Dialogue record too long')
            records.append(RECORD.pack(SPEAKERS.index(speaker),int(bool(event['interact'])),len(raw))+raw)
    offset=HEAD.size+len(records)*ENTRY.size;table=[]
    for record in records:
        table.append(ENTRY.pack(offset,len(record)));offset+=len(record)
    return HEAD.pack(b'RNT1',1,len(records))+b''.join(table)+b''.join(records)

def unpack(data):
    magic,version,count=HEAD.unpack_from(data)
    if magic!=b'RNT1' or version!=1 or HEAD.size+count*ENTRY.size>len(data):raise ValueError('Invalid dialogue archive')
    out=[]
    for i in range(count):
        offset,size=ENTRY.unpack_from(data,HEAD.size+i*ENTRY.size)
        if offset<HEAD.size+count*ENTRY.size or offset+size>len(data) or size<RECORD.size:raise ValueError('Invalid dialogue range')
        speaker,flags,n=RECORD.unpack_from(data,offset)
        if speaker>=len(SPEAKERS) or size!=RECORD.size+n:raise ValueError('Invalid dialogue record')
        out.append((SPEAKERS[speaker] or None,bool(flags),data[offset+RECORD.size:offset+size].decode('utf-8')))
    return out

def main():
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,default=Path('generated/story-manifest.json'));p.add_argument('--output',type=Path,default=Path('generated/RNCTXT.DAT'));args=p.parse_args()
    doc=json.loads(args.source.read_text());blob=pack(doc);got=unpack(blob)
    expected=[(e['who'],bool(e['interact']),e['text']) for ch in doc['chapters'] for e in ch['events'] if e['kind']=='Say']
    if got!=expected:raise ValueError('Dialogue round-trip mismatch')
    args.output.write_bytes(blob);print(f'{len(got)} dialogue statements, {len(blob):,} bytes, exact UTF-8 and tags verified')
if __name__=='__main__':main()
