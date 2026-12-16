"""Make the public player's icons, type and menu without any game files."""
from pathlib import Path
from random import Random
from PIL import Image, ImageDraw
from pixels import GLYPHS, cell

out = Path('build')
out.mkdir(exist_ok=True)
rng = Random(26)
glyphs = {c: cell(GLYPHS[c]) for c in sorted(GLYPHS)}


def array(kind, name, values):
    return f'static const {kind} {name}={{' + ','.join(map(str, values)) + '};\n'


def rows(data):
    return ['{' + ','.join(map(str, row)) + '}' for row in data]


for size in (1, 2):
    name = 'story_font_small' if size == 1 else 'story_font'
    cells = []
    for glyph in glyphs.values():
        if size == 1:
            cells.append(glyph)
        else:
            cells.append([sum(mask for bit, mask in ((4, 192), (2, 48), (1, 12)) if line & bit)
                          for line in glyph for _ in range(2)])
    (out / (name+'.h')).write_text(array('unsigned short',name+'_codes[]',glyphs) +
        array('unsigned char',name+'[]['+str(size*7)+']',rows(cells)))

snow = ''
for name, count in [('snow_alpha',5), ('snow_title_alpha',10)]:
    masks = []
    for i in range(count):
        a = 90+15*i
        masks.append([0,0,0,0, 0,a,a//2,0, 0,a//2,a//4,0, 0,0,0,0])
    snow += array('unsigned char',name+'[][16]',rows(masks))
(out/'snow_sprites.h').write_text(snow)


def letters(draw, x, y, size, word, color):
    for char in word:
        for j, row in enumerate(glyphs[ord(char)]):
            for i in range(3):
                if row & (4 >> i):
                    u,v=x+i*size,y+j*size
                    draw.rectangle((u,v,u+size-1,v+size-1),color)
        x += 4*size


def rgb565(rgb):
    r,g,b=rgb
    return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)


menu=Image.new('RGB',(384,216),'#251629')
d=ImageDraw.Draw(menu)
for y in range(155):
    t=y/154
    d.line((86,y,383,y),(int(47+t*197),int(24+t*112),int(58+t*73)))
for i in range(90):
    d.point((rng.randrange(86,384),rng.randrange(130)),'#ffd7bd')
d.ellipse((284,86,335,137),'#ffe8c2')
for level,color in enumerate(['#9e495f','#6f3454','#401f3b','#241329']):
    pts=[(x,141+level*20-rng.randrange(8,45)) for x in range(86,408,20)]
    d.polygon(pts+[(384,216),(86,216)],color)
    for (x,y),(u,v) in zip(pts,pts[1:]):
        d.line((x,y,u,v),'#e69c92',2)
for x in range(88,384,5):
    y=rng.randint(179,217)
    h=rng.randint(12,50)
    d.polygon([(x,y-h),(x-6,y),(x+6,y)],'#1c1324')
d.rectangle((0,0,85,216),'#211524')
d.line((85,0,85,215),'#ad5763')
letters(d,15,19,2,'FX-CG50','#efb7a7')
letters(d,120,29,10,'RENCAS','#ffe9cf')
letters(d,121,90,2,'VISUAL NOVEL PLAYER','#ffdcc2')
(out/'menu_native.h').write_text(array('unsigned short','menu_native[384*216]',map(rgb565,menu.getdata())))
background=[v for _ in range(216) for v in (86,0,200,1,98,1)]
(out/'game_menu.h').write_text(array('unsigned short','game_menu_palette[]',[0x20a4,0x38e7]) +
    array('unsigned char','game_menu_image[]',background))
for selected in (False,True):
    icon=Image.new('RGB',(92,64),'#752438' if selected else '#35182e')
    draw=ImageDraw.Draw(icon)
    letters(draw,12,25,3,'RENCAS','#ffe8d4')
    if selected:
        draw.rectangle((0,0,91,63),outline='#ffd8a4',width=2)
    icon.save(out/('selected.png' if selected else 'unselected.png'))
