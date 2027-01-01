# icons.py <out.inc>: writes tools/gt2game/rally_icons.inc, the signs of the rally pages as outlines (our own drawings, 24 x 24).
import sys
from fontTools.pens.recordingPen import RecordingPen
from fontTools.svgLib.path import parse_path
ICONS = {
 'play': 'M6 3L21 12L6 21Z',
 'camera': 'M2 7H7L9 4H15L17 7H22V20H2ZM12 9A4.5 4.5 0 1 0 12 18A4.5 4.5 0 1 0 12 9Z',
 'dial': 'M3 19A10.5 10.5 0 1 1 21 19H17.5A7 7 0 1 0 6.5 19ZM11 15L16.5 7L13.5 16Z',
 'sliders': 'M2 5H10V3H14V5H22V8H14V10H10V8H2ZM2 15H5V13H9V15H22V18H9V20H5V18H2Z',
 'power': 'M10.5 2H13.5V12H10.5ZM7 5V8.5A7 7 0 1 0 17 8.5V5A10 10 0 1 1 7 5Z',
 'screen': 'M2 4H22V17H14V19H17V21H7V19H10V17H2ZM5 7V14H19V7Z',
 'flag': 'M3 2H6V22H3ZM7 3H12V7H17V3H22V7H17V11H22V15H17V11H12V15H7V11H12V7H7Z',
 'sound': 'M2 9H7L13 4V20L7 15H2ZM16 8L18 6.5Q22 12 18 17.5L16 16Q18.5 12 16 8Z',
 'wheel': 'M12 2A10 10 0 1 0 12 22A10 10 0 1 0 12 2ZM12 5A7 7 0 0 1 18.8 10H5.2A7 7 0 0 1 12 5ZM5.2 13L10 14.5L10.5 18.8A7 7 0 0 1 5.2 13ZM13.5 18.8L14 14.5L18.8 13A7 7 0 0 1 13.5 18.8Z',
 'pad': 'M6 6H18Q21 6 22 12Q23 19 20 19Q18 19 16 15H8Q6 19 4 19Q1 19 2 12Q3 6 6 6ZM7 8V10H5V12H7V14H9V12H11V10H9V8ZM16 9V12H19V9Z',
 'car': 'M5 6H17L20 11L23 12V18H20A2.5 2.5 0 0 1 15 18H9A2.5 2.5 0 0 1 4 18H1V12L3 11ZM7 8L5.5 11H17L15.5 8Z',
 'star': 'M12 2L15 9L22 9.5L16.5 14L18.5 21L12 17L5.5 21L7.5 14L2 9.5L9 9Z',
 'disk': 'M2 2H18L22 6V22H2ZM6 4V9H16V4ZM6 13V20H18V13Z',
 'back': 'M11 3V9H22V15H11V21L2 12Z',
 'eye': 'M1 12Q12 -2 23 12Q12 26 1 12ZM12 7A5 5 0 1 0 12 17A5 5 0 1 0 12 7ZM12 9.5A2.5 2.5 0 1 1 12 14.5A2.5 2.5 0 1 1 12 9.5Z',
}
names, first, points = [], [], []
for name, d in ICONS.items():
    pen = RecordingPen(); parse_path(d, pen); start = len(points); now = None
    for op, a in pen.value:
        if op in ('moveTo', 'lineTo'): points.append([a[0], 0]); now = a[0]
        elif op in ('curveTo', 'qCurveTo'):
            c = [now, *a]
            for t in (i / 8 for i in range(1, 9)):
                p = c
                while len(p) > 1: p = [(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t) for (x0, y0), (x1, y1) in zip(p, p[1:])]
                points.append([p[0], 0])
            now = a[-1]
        else: points[-1][1] = 1
    names.append(name); first.append(start)
first.append(len(points))
with open(sys.argv[1], 'w') as o:
    o.write('// Written by scripts/rally/icons.py; do not edit. Hundredths of a 24 x 24 box; y * 2 + last of its outline.\n')
    o.write('enum class Icon { ' + ', '.join('k' + n.capitalize() for n in names) + ' };\n')
    o.write('inline constexpr uint16_t kIconFirst[] = {' + ','.join(map(str, first)) + '};\n')
    v = ['%d,%d' % (round(x * 100), round(y * 100) * 2 + e) for (x, y), e in points]
    o.write('inline constexpr int16_t kIconPoints[] = {\n' + ',\n'.join(','.join(v[i:i + 20]) for i in range(0, len(v), 20)) + '};\n')
print(len(names), len(points))
