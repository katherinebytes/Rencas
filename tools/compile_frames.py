#!/usr/bin/env python3
"""Prototype story-state compiler for Z.A.T.O.'s linear path.

This emits readable scene snapshots for analysis. It does not execute ATL,
transitions or timed effects; the original event archive retains those commands.
"""
import argparse,ast,collections,json,re
from pathlib import Path

IMAGES=Path('data/files/images/images')
PARTICLES={'snow1','snow2','snowred1','snowred2','snowup1','snowup2','snowup3'}

def first_animation_frame(definition):
    atl=definition.get('atl') or {}
    for step in atl.get('statements',[]):
        for expression in step.get('expressions',[]):
            try: value=ast.literal_eval(expression[0])
            except (ValueError,SyntaxError,TypeError):continue
            if isinstance(value,str):return value
    return None

def compile_frames(doc,root):
    images=collections.defaultdict(list)
    for f in root.rglob('*'):
        if f.is_file() and f.suffix.lower() in ('.png','.jpg','.jpeg'):
            images[f.stem.lower()].append(f.relative_to(root.parent).as_posix())
    aliases={};screens={}
    for ch in doc['chapters']:
        for event in ch['events']:
            if event['kind']=='Init':
                for d in event['definitions']:
                    if d.get('type')=='Image' and d.get('imgname'):
                        alias=' '.join(d['imgname']);frame=first_animation_frame(d)
                        if frame:aliases[alias]=frame
                    elif d.get('type')=='Screen':
                        screen=d.get('screen',{}); children=screen.get('children',[])
                        if len(children)==1 and children[0].get('name')=='text':
                            try:screens[screen['name']]=ast.literal_eval(children[0]['positional'][0])
                            except (ValueError,SyntaxError,KeyError,IndexError):pass
    layers=[];frames=[];unresolved=[];missing_sides=[];nvl=False;window=True;side_attribute=None;current_speaker=None;nvl_start=None;pending=[];dirty=False
    def resolve(name):
        target=aliases.get(name,name)
        target={'side as whoa':'side as woah','side as toubled':'side as troubled'}.get(target.lower(),target)
        matches=images[target.lower()]
        if len(matches)==1:return matches[0]
        return None
    def drop(tag):
        nonlocal layers
        layers=[layer for layer in layers if layer['tag']!=tag]
    def flush(transition='none'):
        nonlocal dirty
        pending.append({'kind':'scene','transition':transition,'nvl':nvl,'window':window,
                        'layers':[dict(layer) for layer in layers]})
        dirty=False
    def emit(frame):
        nonlocal pending
        if dirty:flush()
        frame['before']=pending;frames.append(frame);pending=[]
    for ch in doc['chapters']:
        for event in ch['events']:
            kind=event['kind'];line=event['line']
            if kind=='Scene':
                dirty=True;layers=[]
                if event['image'] and event['image']!=['black']:
                    name=' '.join(event['image']);path=resolve(name)
                    if not path:unresolved.append((ch['name'],line,name))
                    else:
                        layer={'tag':event['image'][0],'name':name,'path':path,'at':event['at']}
                        if name in aliases:layer['animation']=name
                        layers.append(layer)
            elif kind=='Show':
                dirty=True;words=event['image']
                if not words:unresolved.append((ch['name'],line,'expression'));continue
                tag=event['tag'] or words[0];name=' '.join(words);drop(tag)
                if tag=='text':
                    try:value=ast.literal_eval(words[1])
                    except (IndexError,ValueError,SyntaxError):unresolved.append((ch['name'],line,name));continue
                    layer={'tag':tag,'name':name,'overlay':value,'at':event['at']}
                elif name in PARTICLES:
                    layer={'tag':tag,'name':name,'particle':True,'at':event['at']}
                    for step in (event.get('atl') or {}).get('statements',[]):
                        for key,value in step.get('properties',[]):
                            if key=='blend':
                                try:layer[key]=ast.literal_eval(value)
                                except (ValueError,SyntaxError):unresolved.append((ch['name'],line,'unsupported '+key+' '+value))
                else:
                    path=resolve(name)
                    if not path:unresolved.append((ch['name'],line,name));continue
                    layer={'tag':tag,'name':name,'path':path,'at':event['at']}
                    if name in aliases:layer['animation']=name
                    transform={}
                    for step in (event.get('atl') or {}).get('statements',[]):
                        for key,value in step.get('properties',[]):
                            if key in ('alpha','blend'):
                                try:layer[key]=ast.literal_eval(value)
                                except (ValueError,SyntaxError):unresolved.append((ch['name'],line,'unsupported '+key+' '+value))
                            elif key in ('zoom','xzoom','anchor','pos','yalign'):
                                try:parsed=ast.literal_eval(value)
                                except (ValueError,SyntaxError):unresolved.append((ch['name'],line,'unsupported '+key+' '+value));continue
                                if key=='zoom' and float(step.get('duration') or 0)>0:
                                    transform['zoom_to']=parsed;transform['duration']=float(step['duration']);transform['warper']=step.get('warper') or 'linear'
                                else:transform[key]=parsed
                    if 'shaking' in event.get('at',[]):transform['shake']=True
                    if transform:layer['transform']=transform
                behind=event['behind']; insert=len(layers)
                for i,item in enumerate(layers):
                    if item['tag'] in behind:insert=i;break
                layers.insert(insert,layer)
                # The game uses displayable text cards between dialogue lines.
                # Emit an explicit readable stop so a snapshot-only player does
                # not silently discard them; exact timing is handled later.
                if tag=='text':
                    emit({'chapter':ch['name'],'line':line,'who':'centered','text':layer['overlay'],
                                   'interact':True,'standalone':True,'nvl':False,'nvl_start':None,
                                   'window':False,'side':None,'layers':[dict(item) for item in layers]})
            elif kind=='Hide':
                dirty=True
                if event['image']==['nvl']:nvl=False;nvl_start=None
                if event['image']:drop(event['image'][0])
            elif kind=='With':
                transition=event['transition']
                if transition!='None':flush(transition)
            elif kind=='Python':
                source=event['source'];match=re.fullmatch(r'renpy\.pause\s*\(\s*([0-9.]+)\s*(?:,\s*hard\s*=\s*(True|False))?\s*\)',source)
                if match:
                    if dirty:flush()
                    pending.append({'kind':'pause','milliseconds':round(float(match.group(1))*1000),'hard':match.group(2)=='True'})
                elif source.startswith('renpy.pause'):
                    unresolved.append((ch['name'],line,'unsupported pause: '+source))
            elif kind=='UserStatement':
                statement=event['statement']
                match=re.fullmatch(r'pause\s+(?:\(\s*([0-9.]+)\s*\)|([0-9.]+))',statement)
                if match:
                    if dirty:flush()
                    pending.append({'kind':'pause','milliseconds':round(float(match.group(1) or match.group(2))*1000),'hard':False})
                if statement in ('nvl show','nvl hide','nvl clear','window show','window hide') or statement.startswith(('show screen ','hide screen ')):dirty=True
                if statement=='nvl show':nvl=True;nvl_start=None
                elif statement=='nvl hide':nvl=False;nvl_start=None
                elif statement=='nvl clear':nvl_start=None
                elif statement=='window show':window=True
                elif statement=='window hide':window=False
                elif statement.startswith('show screen '):
                    name=statement.split()[2]; tag='screen '+name;drop(tag)
                    if name in screens:layers.append({'tag':tag,'name':name,'overlay':screens[name],'at':['date']})
                    else:unresolved.append((ch['name'],line,tag))
                elif statement.startswith('hide screen '):drop('screen '+statement.split()[2])
            elif kind=='Say':
                if event['who']=='n' and not nvl:nvl=True;nvl_start=None
                if nvl and nvl_start is None:nvl_start=len(frames)
                if event['who']!='extend':current_speaker=event['who']
                if current_speaker=='a' and event['attributes']:
                    side_attribute=event['attributes'][0]
                side=resolve('side as '+side_attribute) if side_attribute and current_speaker=='a' else None
                # Record missing portraits only at the statement that requests them.
                if event['who']=='a' and event['attributes'] and not side:missing_sides.append((ch['name'],line,'side as '+side_attribute))
                emit({'chapter':ch['name'],'line':line,'who':event['who'],'text':event['text'],
                               'interact':event['interact'],'standalone':False,'nvl':nvl,'nvl_start':nvl_start,'window':window,'side':side,
                               'style':'centered' if current_speaker=='centered' else 'normal',
                               'layers':[dict(layer) for layer in layers]})
    return {'frames':frames,'trailing':pending,'unresolved':unresolved,'missing_sides':missing_sides,'aliases':aliases}

def main():
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,default=Path('generated/story-manifest.json'));p.add_argument('--root',type=Path,default=IMAGES);p.add_argument('--output',type=Path,default=Path('generated/scene-snapshots.json'));a=p.parse_args()
    data=compile_frames(json.loads(a.source.read_text()),a.root)
    a.output.write_text(json.dumps(data,ensure_ascii=False,separators=(',',':')))
    print(f"{len(data['frames'])} dialogue snapshots; {len(data['aliases'])} animation aliases; {len(data['unresolved'])} unresolved references; {len(data['missing_sides'])} missing side portraits")
    for x in data['unresolved'][:40]:print(x)
    if data['unresolved']:raise SystemExit(1)
if __name__=='__main__':main()
