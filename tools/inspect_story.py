#!/usr/bin/env python3
"""Inspect the actual compiled Ren'Py story nodes, without executing game code.

Reads the local extraction made by prepare.py.
Writes a local intermediate manifest; this is not yet calculator bytecode.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import sys

ARCHIVE = Path.cwd()
ORDER = ['script', 'ep1', 'ep2d1', 'ep2d2', 'ep2d3', 'ep2d4', 'ep2d5', 'ep2d6', 'ep2d7', 'ep3']
SUPPORTED_NODES = {'Say','Scene','Show','Hide','With','UserStatement','Python','Init','Jump','Return'}

def serialize(value, stack=None):
    """Copy AST/ATL data into JSON without following Ren'Py's linked-list pointers."""
    if value is None or isinstance(value, (str, int, float, bool)):
        return value
    if isinstance(value, bytes):
        return {'bytes_hex': value.hex()}
    if isinstance(value, (tuple, list)):
        return [serialize(v, stack) for v in value]
    if isinstance(value, dict):
        return {str(k): serialize(v, stack) for k,v in value.items()}
    if not hasattr(value, '__dict__'):
        raise TypeError(f'Unsupported compiled value: {type(value)}')
    stack = set() if stack is None else stack
    ident=id(value)
    if ident in stack:
        raise ValueError(f'Unexpected AST cycle in {type(value).__name__}')
    stack.add(ident)
    result={'type':type(value).__name__}
    for key, entry in vars(value).items():
        if key not in ('next', 'bytecode'):
            result[key]=serialize(entry, stack)
    stack.remove(ident)
    return result

def inspect(archive):
    sys.path.insert(0, str(Path(__file__).resolve().parent / 'vendor/unrpyc'))
    import unrpyc
    scripts = archive / 'data/files/scripts'
    chapters = []
    initialization = []
    counts = Counter()
    python_commands = Counter()
    user_commands = Counter()
    transitions = Counter()
    show_names = Counter()
    speakers = Counter()
    for name in ORDER:
        nodes = unrpyc.get_ast(scripts / (name + '.rpyc'), False, unrpyc.Context())
        initialization.extend({'file':name,'line':getattr(n,'linenumber',None),'node':serialize(n)} for n in nodes if type(n).__name__ == 'Init')
        label = 'start' if name == 'script' else name
        matches = [n for n in nodes if type(n).__name__ == 'Label' and n.name == label]
        if len(matches) != 1:
            raise ValueError(f'{name}: expected one {label} label, got {len(matches)}')
        events=[]
        for n in matches[0].block:
            kind=type(n).__name__
            if kind not in SUPPORTED_NODES:
                raise ValueError(f'{name}:{n.linenumber}: unclassified {kind}')
            item={'kind':kind,'line':n.linenumber,'compiled':serialize(n)}
            if kind == 'Say':
                item.update(who=str(n.who) if n.who is not None else None, text=n.what,
                            interact=n.interact, attributes=serialize(n.attributes),
                            transition=str(n.with_) if n.with_ is not None else None)
                speakers[item['who'] or '(narrator)'] += 1
            elif kind in ('Show','Hide','Scene'):
                spec=n.imspec
                item.update(image=list(spec[0]) if spec[0] else [], expression=str(spec[1]) if spec[1] else None,
                            tag=spec[2], at=[str(v) for v in spec[3]], layer=spec[4],
                            zorder=str(spec[5]) if spec[5] is not None else None,
                            behind=list(spec[6]), atl=serialize(getattr(n,'atl',None)))
                if kind=='Show': show_names[' '.join(item['image']) or '(expression)'] += 1
            elif kind == 'Python':
                item['source']=n.code.source;python_commands[n.code.source] += 1
            elif kind == 'UserStatement':
                item['statement']=n.line;user_commands[n.line] += 1
            elif kind == 'With':
                item['transition']=str(n.expr); transitions[str(n.expr)] += 1
            elif kind == 'Init':
                item['definitions']=[serialize(x) for x in n.block]
            elif kind == 'Jump':
                item.update(target=n.target, expression=n.expression)
            elif kind == 'Return':
                item['expression']=n.expression
            counts[kind]+=1;events.append(item)
        chapters.append({'name':name,'label':label,'events':events})
    return {'schema':1,'source':'Z.A.T.O. compiled Ren\'Py scripts','chapters':chapters,'initialization':initialization,
            'summary':{'node_counts':dict(counts),'speakers':dict(speakers),
                       'transitions':dict(transitions),'python_commands':dict(python_commands),
                       'user_commands':dict(user_commands),'show_names':dict(show_names)}}

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--archive',type=Path,default=ARCHIVE)
    ap.add_argument('--output',type=Path,default=Path('generated/story-manifest.json'))
    args=ap.parse_args(); data=inspect(args.archive)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n')
    print('Wrote',args.output,'with',len(data['chapters']),'chapters and',data['summary']['node_counts'])
if __name__=='__main__':main()
