"""The Tuning Shop's pictures of parts, cut out of the photographs in the player's own GT2 (gtmenu/commonpic.dat), in black and white.
Parts GT2 has no photograph of are our own drawings, db/part-pictures. Used by finish_gt4_data.py."""
from pathlib import Path
import shutil
import struct

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

OWN = Path(__file__).resolve().parents[1]/'db/part-pictures'
# name: number of the photograph, box
CROPS = {
    'brakes': (84, 0, 122, 288, 338), 'abs': (85, 130, 130, 490, 400), 'clutch': (86, 0, 122, 272, 326), 'flywheel': (87, 6, 122, 266, 317),
    'gears': (88, 0, 122, 272, 326), 'sequential': (88, 100, 122, 260, 242), 'pistons': (90, 20, 122, 268, 308),
    'head': (92, 16, 122, 272, 314), 'ecu': (93, 10, 122, 274, 320), 'cage': (97, 60, 122, 256, 269), 'stripped': (97, 0, 122, 160, 242),
    'carbon': (98, 110, 150, 470, 420), 'intercooler': (104, 8, 122, 300, 341), 'diff': (449, 30, 122, 254, 290),
    'driveshaft': (450, 0, 122, 288, 338), 'headers': (451, 140, 128, 244, 206), 'cams': (451, 140, 180, 268, 276),
    'exhaust': (452, 0, 122, 264, 320), 'silencer': (452, 85, 190, 261, 322), 'coilovers': (453, 10, 122, 276, 322),
    'springs': (453, 60, 122, 268, 278), 'turbo': (456, 16, 122, 288, 326),
    'tyre-dirt': (100, 0, 122, 264, 320), 'tyre-slick': (101, 0, 122, 264, 320), 'tyre-sport': (102, 0, 122, 264, 320),
    'tyre-road': (455, 0, 122, 264, 320)}
# the parts next to it on the same photograph, in the picture of 600 x 450
HIDDEN = {'headers': [[(600, 225), (600, 450), (190, 450), (225, 395), (450, 300)]],
          'cams': [[(0, 0), (600, 0), (600, 15), (330, 175), (150, 270), (60, 260), (0, 280)]],
          'silencer': [[(150, 0), (520, 0), (520, 60), (280, 80)]]}


def photograph(entry):
    """A GTMP picture as RGB, 512 x 504."""
    if entry[:4] != b'GTMP':
        raise ValueError('GT2 menu picture')
    colours = np.frombuffer(entry, '<u2', 4096, 0x1F84).astype(int).reshape(8, 512)
    rgb = (np.stack([colours & 31, colours >> 5 & 31, colours >> 10 & 31], -1)*255//31).astype(np.uint8)
    pixels = np.frombuffer(entry, np.uint8, offset=0x4000).reshape(-1, 512)
    out = np.zeros((504, 512, 3), np.uint8)
    for w in struct.unpack_from('<2016I', entry, 4):
        y, high = (w >> 8 & 255)*8, w >> 16
        x = (w & (63 if w & 0x80 else 255))*16
        if y >= 504 or x >= 512:
            continue
        if w & 0x80:
            out[y:y + 8, x:x + 16] = [(high >> s & 31)*255//31 for s in (0, 5, 10)]
            continue
        u, v, k = (high & 15)*16 + (256 if high & 16 else 0), (w >> 18 & 0xF8) + (256 if high & 0x400 else 0), w >> 28
        if v + 8 <= len(pixels):
            out[y:y + 8, x:x + 16] = rgb[k >> 1, 256*(k & 1) + pixels[v:v + 8, u:u + 16].astype(int)]
    return Image.fromarray(out)


def finished(name, m):
    if name in ('abs', 'carbon'):  # these photographs lie under the page's orange dots
        a = np.asarray(m).astype(float)
        dots = Image.fromarray(((a[..., 0] > a[..., 2] + 60)*255).astype('u1')).filter(ImageFilter.MaxFilter(5))
        seen = (np.asarray(dots) == 0)[..., None]
        around = [np.asarray(Image.fromarray((v*255).clip(0, 255).astype('u1')).filter(ImageFilter.GaussianBlur(9)), float)/255
                  for v in (a/255*seen, np.repeat(seen, 3, -1))]
        m = Image.fromarray(np.where(seen, a, around[0]/np.maximum(around[1], .02)*255).clip(0, 255).astype('u1'))
    m = m.convert('L').resize((600, 450), Image.LANCZOS)
    for shape in HIDDEN.get(name, ()):
        ImageDraw.Draw(m).polygon(shape, fill=0)
    if name == 'headers':
        m = ImageChops.offset(m, 130, 0)
    a = np.asarray(m, float)/255
    low, high = np.percentile(a, 2), max(np.percentile(a, 99.7), .35 if name in ('abs', 'carbon') else .82)
    a = np.clip((a - low)/(high - low), 0, 1)**(.8 if name in ('gears', 'sequential', 'flywheel') else 1)
    y, x = np.mgrid[0:450, 0:600]
    a *= np.clip(np.minimum.reduce([x, 599 - x, y, 449 - y])/26, 0, 1)**.8  # soft edges
    return Image.fromarray((a*255).round().astype('u1'))


def build(menus, out):
    """`menus`: the folder gtmenu of the installed GT2."""
    out.mkdir(parents=True)
    for f in sorted(OWN.glob('*.png')):
        shutil.copyfile(f, out/f.name)
    index, data = (menus/'commonpic.idx').read_bytes(), menus/'commonpic.dat'
    count = struct.unpack_from('<I', index)[0]
    at = struct.unpack_from(f'<{count + 1}I', index, 4)
    with data.open('rb') as stream:
        for name, (k, *box) in CROPS.items():
            stream.seek(at[k])
            finished(name, photograph(stream.read(at[k + 1] - at[k])).crop(box)).save(out/f'{name}.png')
