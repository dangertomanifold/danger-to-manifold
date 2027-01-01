# bake.py <folder of the unpacked @fontsource-variable/archivo package> <out.h>: writes src/gt2view/race_word_font.h.
# Needs fontTools with brotli, and Pillow.
import sys, tempfile
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from PIL import Image, ImageDraw, ImageFont
T = tempfile.mkdtemp()
SHEAR = .176  # the plates lean by ten degrees, and the letters on them with them
ALL = ''.join(chr(c) for c in range(33, 127)) + '±ĄąĆćĘęŁłŃńÓóŚśŹźŻż'
LARGE = '0123456789' + ''.join(sorted(set('STARTREPLAYPOWTÓRKA')))

def face(weight, width, cap):
    paths, maps = [], []
    for part in ('latin', 'latin-ext'):
        f = TTFont(f'{sys.argv[1]}/files/archivo-{part}-standard-italic.woff2')
        f = instantiateVariableFont(f, {'wght': weight, 'wdth': width}); f.flavor = None
        paths.append(f'{T}/{part}-{weight}-{width}.ttf'); f.save(paths[-1]); maps.append(f.getBestCmap())
    size = cap
    for _ in range(6): size = size * cap / -ImageFont.truetype(paths[0], size).getbbox('H', anchor='ls')[1]
    return paths, maps, size

def emit(out, name, letters, weight, width, cap):
    paths, maps, size = face(weight, width, cap); glyphs, data, off, m = [], [], 0, 4  # drawn four times as large, leant, then reduced
    for c in letters:
        k = 0 if ord(c) in maps[0] else 1
        assert ord(c) in maps[k], c
        f = ImageFont.truetype(paths[k], size); x0, y0, x1, y1 = f.getbbox(c, anchor='ls'); y0 -= 1; y1 += 1
        X0 = int(x0 - SHEAR * max(y1, 0)) - 2; W, H = int(x1 - SHEAR * min(y0, 0)) + 2 - X0, y1 - y0
        im = Image.new('L', (W * m, H * m)); ImageDraw.Draw(im).text((-X0 * m, -y0 * m), c, font=ImageFont.truetype(paths[k], size * m), fill=255, anchor='ls')
        im = im.transform(im.size, Image.AFFINE, (1, SHEAR, SHEAR * y0 * m, 0, 1, 0), Image.BICUBIC).resize((W, H), Image.BOX)
        b = im.getbbox(); im = im.crop(b); W, H = im.size
        glyphs.append((ord(c), X0 + b[0], -(y0 + b[1]), W, H, round(f.getlength(c) * 16), off)); off += W * H
        data.append(''.join('%x' % ((v * 15 + 127) // 255) for v in im.tobytes()))
    space = round(ImageFont.truetype(paths[0], size).getlength(' ') * 16); s = ''.join(data)
    out.write(f'inline constexpr Glyph k{name}Glyphs[] = {{\n' + ',\n'.join(','.join('{%d,%d,%d,%d,%d,%d,%d}' % g for g in glyphs[i:i + 6]) for i in range(0, len(glyphs), 6)) + '};\n')
    out.write(f'inline constexpr char k{name}Coverage[] =\n' + '\n'.join('"' + s[i:i + 150] + '"' for i in range(0, len(s), 150)) + ';\n')
    out.write(f'inline constexpr Font k{name} = {{{cap}, {space}, k{name}Glyphs, {len(glyphs)}, k{name}Coverage}};\n')
    print(name, len(glyphs), off)

with open(sys.argv[2], 'w') as o:
    o.write('''#pragma once
// Glyph coverage of the race HUD's words (race_words.h): Archivo Italic, leant a little more, SIL Open Font License 1.1
// (third_party/archivo-OFL.txt), with its own Polish letters. Large, so that a 4K screen has sharp ones. Written by scripts/race_words/bake.py; do not edit.
#include <cstdint>
namespace gt2view::word_font {
struct Glyph { uint16_t code; int16_t left, top; uint16_t width, height, advance; uint32_t offset; }; // texels from the pen and up from the line; advance in 1/16
struct Font { int cap, space; const Glyph* glyphs; int count; const char* coverage; }; // a hex digit per texel
''')
    emit(o, 'Word', ALL, 860, 114, 68)
    emit(o, 'Large', LARGE, 900, 122, 140)
    o.write('} // namespace gt2view::word_font\n')
