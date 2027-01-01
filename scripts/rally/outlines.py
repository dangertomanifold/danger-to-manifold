# outlines.py <folder of the unpacked @fontsource-variable/archivo package> <out.inc>: writes tools/gt2game/rally_font.inc.
# Needs fontTools with brotli, and uharfbuzz. The letters stay outlines, so that one table serves every size.
import sys, tempfile
import uharfbuzz as hb
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
T = tempfile.mkdtemp()
LETTERS = ''.join(chr(c) for c in range(32, 127)) + '±°ĄąĆćĘęŁłŃńÓóŚśŹźŻżéèêëáàâäçñöôüúíîåøßÉÖÜÄ–'

def face(weight, width):
    out = []
    for part in ('latin', 'latin-ext'):
        f = TTFont(f'{sys.argv[1]}/files/archivo-{part}-standard-italic.woff2')
        f = instantiateVariableFont(f, {'wght': weight, 'wdth': width}); f.flavor = None
        p = f'{T}/{part}-{weight}-{width}.ttf'; f.save(p); out.append((f, f.getBestCmap(), p))
    return out

def emit(o, name, weight, width):
    fonts = face(weight, width); glyphs, points = [], []
    unit = 1000 / fonts[0][0]['head'].unitsPerEm
    cap = fonts[0][0]['OS/2'].sCapHeight * unit
    for c in sorted(LETTERS):
        f, cmap, _ = next(x for x in fonts if ord(c) in x[1])
        gs = f.getGlyphSet(); pen = DecomposingRecordingPen(gs); gs[cmap[ord(c)]].draw(pen); first = len(points)
        def add(p, on, end=0):
            x, y = p
            points.append([round(x * unit) * 2 + on, round(y * unit) * 2, ]); points[-1][1] += end
        for op, a in pen.value:
            if op == 'moveTo': add(a[0], 1)
            elif op == 'lineTo': add(a[0], 1)
            elif op == 'qCurveTo':
                if a[-1] is None: a = a[:-1]; [add(p, 0) for p in a]
                else: [add(p, 0) for p in a[:-1]]; add(a[-1], 1)
            elif op in ('closePath', 'endPath'): points[-1][1] += 1
            else: raise SystemExit(op)
        glyphs.append((ord(c), round(gs[cmap[ord(c)]].width * unit), first, len(points) - first))
    kern = []
    for f, cmap, path in fonts[:1]:
        font = hb.Font(hb.Face(hb.Blob.from_file_path(path))); have = [c for c in sorted(LETTERS) if ord(c) in cmap]
        wide = {c: f['hmtx'][cmap[ord(c)]][0] for c in have}
        for a in have:
            for b in have:
                buf = hb.Buffer(); buf.add_str(a + b); buf.guess_segment_properties(); hb.shape(font, buf, {'kern': True, 'liga': False})
                k = round((sum(p.x_advance for p in buf.glyph_positions) - wide[a] - wide[b]) * unit)
                if abs(k) >= 8: kern.append((ord(a), ord(b), k))
    rows = lambda items, n: ',\n'.join(','.join(items[i:i + n]) for i in range(0, len(items), n))
    o.write(f'inline constexpr Glyph k{name}Glyphs[] = {{\n' + rows(['{%d,%d,%d,%d}' % g for g in glyphs], 10) + '};\n')
    o.write(f'inline constexpr int16_t k{name}Points[] = {{\n' + rows(['%d,%d' % tuple(p) for p in points], 20) + '};\n')
    o.write(f'inline constexpr Kern k{name}Kerns[] = {{\n' + rows(['{%d,%d,%d}' % k for k in kern], 14) + '};\n')
    o.write(f'inline constexpr Face k{name} = {{{round(cap)}, k{name}Glyphs, {len(glyphs)}, k{name}Points, k{name}Kerns, {len(kern)}}};\n')
    print(name, len(glyphs), len(points), len(kern), cap)

with open(sys.argv[2], 'w') as o:
    o.write('''// The outlines of the rally pages' letters (rally_board.h): Archivo Italic, SIL Open Font License 1.1 (third_party/archivo-OFL.txt).
// Written by scripts/rally/outlines.py; do not edit. Thousandths of the letters' size, up from the line; a point is x * 2 + on the curve, y * 2 + last of its contour.
''')
    emit(o, 'Title', 900, 125)
    emit(o, 'Bold', 850, 113)
    emit(o, 'Plain', 650, 104)
