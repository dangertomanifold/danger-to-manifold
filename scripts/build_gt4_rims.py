"""The aftermarket wheels of the Wheel Shop, from the player's own discs: GT4's 3D rims (wheel/menu/*w) and GT2's pictures
(carwheel/). Writes rims/NNN.rim (model and pictures), rims.txt (the list) and thumbs.png. The numbers of the list are in saved
games: new wheels only ever go to its end. Used by finish_gt4_data.py; the format is read by src/gt2export/fitted_rims.h.
"""
from pathlib import Path
import struct

import numpy as np
from PIL import Image

import gt4_mdls
from build_gt4_expansion import u32

MAKERS = [('bbs_', 'bb', 'BBS'), ('brdg', 'br', 'Bridgestone'), ('dnlp', 'du', 'Dunlop'), ('enke', 'en', 'Enkei'), ('flkn', 'fa', 'Falken'),
          ('oz__', 'oz', 'OZ Racing'), ('pdi_', '--', 'Polyphony'), ('rays', 'ra', 'RAYS'), ('spln', 'sp', 'Speedline'), ('ykhm', 'yo', 'Yokohama')]
SIZES = range(12, 23)  # inches; kFirstInch of fitted_rims.h
T = 96                 # a thumbnail


def check(ok, what):
    if not ok:
        raise ValueError(what)


def rim(g, path):
    ms = g.ModelSet(path.read_bytes(), 0); tris, tx = g.collect_triangles(ms, g.draw_list(ms, 0))
    tris = [t for t in tris if t[4] in (None, (68, 0)) and t[3] in tx]   # 68 = plain alpha: chrome centres; check(tris, f'{path.name}: no opaque triangles')
    P = np.array([[v['pos'] for v in t[:3]] for t in tris], float); N = np.array([[v['nrm'] or (-1, 0, 0) for v in t[:3]] for t in tris], float); UV = np.array([[v['uv'] for v in t[:3]] for t in tris], float)
    r = np.hypot(P[..., 1], P[..., 2]).max(); check(.8 < r < 1.3, f'{path.name}: radius {r}')
    P /= r; P[..., 0] *= -1                                        # x now points out of the wheel
    P[..., 0] *= min(1, .55 / -P[..., 0].min())                     # the deepest dishes must fit into a narrow wheel
    N /= np.maximum(1e-6, np.linalg.norm(N, axis=2, keepdims=True))
    shade = .42 + .58 * np.abs(N[..., 0])
    keys = sorted({t[3] for t in tris}); images = []
    for k in keys:                                                 # brighter: GT4 lays a reflection over the picture
        w, h, px = tx[k]; a = np.array(px, np.uint32).reshape(h, w); im = np.stack([*(np.minimum(255, (a >> k & 255) * 1.35 + 4) for k in (0, 8, 16)), np.where(a >> 24 >= 0x30, 255, 0)], -1).astype(np.uint8); images.append(im)
    which = np.array([keys.index(t[3]) for t in tris])
    return P, UV, shade, which, images


def thumb(P, UV, shade, which, images, size):
    """Orthographic, from outside; also the picture that proves the converted numbers."""
    S = size * 3; img = np.zeros((S, S, 4), np.uint8); z = np.full((S, S), -9.)
    X, Y = S / 2 - P[..., 2] * S * .485, S / 2 - P[..., 1] * S * .485
    for i in range(len(P)):
        x, y = X[i], Y[i]; area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if abs(area) < 1e-9: continue
        x0, x1, y0, y1 = max(0, int(x.min())), min(S - 1, int(x.max()) + 1), max(0, int(y.min())), min(S - 1, int(y.max()) + 1)
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
        a = ((x[1] - gx) * (y[2] - gy) - (x[2] - gx) * (y[1] - gy)) / area; b = ((x[2] - gx) * (y[0] - gy) - (x[0] - gx) * (y[2] - gy)) / area; c = 1 - a - b
        d = a * P[i, 0, 0] + b * P[i, 1, 0] + c * P[i, 2, 0]; at = (a >= 0) & (b >= 0) & (c >= 0) & (d > z[y0:y1 + 1, x0:x1 + 1])
        if not at.any(): continue
        t = images[which[i]]; u = np.floor((a * UV[i, 0, 0] + b * UV[i, 1, 0] + c * UV[i, 2, 0]) * t.shape[1]).astype(int) % t.shape[1]; v = np.floor((a * UV[i, 0, 1] + b * UV[i, 1, 1] + c * UV[i, 2, 1]) * t.shape[0]).astype(int) % t.shape[0]
        s = t[v, u].astype(float); at &= s[..., 3] > 0; s[..., :3] *= (a * shade[i, 0] + b * shade[i, 1] + c * shade[i, 2])[..., None]
        img[y0:y1 + 1, x0:x1 + 1][at] = s[at].astype(np.uint8); z[y0:y1 + 1, x0:x1 + 1][at] = d[at]
    return Image.fromarray(img).resize((size, size), Image.BOX)


def tim(path):
    d = path.read_bytes(); check(d[:4] == b'\x10\0\0\0' and d[4] & 15 == 8, f'{path.name}: not a 4-bit TIM')
    n = u32(d, 8); clut = struct.unpack_from('<16H', d, 20); at = 8 + n; w, h = struct.unpack_from('<2H', d, at + 8); px = d[at + 12:at + 12 + w * 2 * h]
    im = np.zeros((h, w * 4, 4), np.uint8)
    for i, b in enumerate(px):
        for k in (0, 1):
            c = clut[b >> 4 * k & 15]; im[i // (w * 2), i % (w * 2) * 2 + k] = [(c >> s & 31) * 255 // 31 for s in (0, 5, 10)] + [255 if c else 0]
    return Image.fromarray(im[:48, :48]).resize((T, T), Image.NEAREST)


def build(gt4, gt2, out):
    """(3D rims, all wheels)"""
    out.mkdir(parents=True)
    lines, thumbs = [], []
    for four, two, maker in MAKERS:
        for k, f in enumerate(sorted(gt4.glob(four + '*w')), 1):
            P, UV, shade, which, images = rim(gt4_mdls, f)
            n = len(lines)
            thumbs.append(thumb(P, UV, shade, which, images, T))
            check(np.abs(UV).max() < 8 and np.abs(P).max() < 2, f'{f.name}: out of range')
            order = np.argsort(which, kind='stable')
            b = b'RIM1' + struct.pack('<2H', len(images), len(P)*3) + b''.join(struct.pack('<2H', i.shape[1], i.shape[0]) for i in images)
            q = np.zeros((len(P)*3, 6), '<i2')
            q[:, :3] = np.round(P[order].reshape(-1, 3)*16384)
            q[:, 3:5] = np.round(UV[order].reshape(-1, 2)*4096)
            q[:, 5] = np.round(shade[order].reshape(-1)*255).astype(int) | np.repeat(which[order], 3) << 8
            (out/f'{n:03d}.rim').write_bytes(b + q.tobytes() + b''.join(i.tobytes() for i in images))
            lines.append(f'{maker}\t{maker} {k:02d}\t{n:03d}.rim')
    first = len(lines)
    check(first > 0, 'no GT4 wheels')
    for four, two, maker in MAKERS:
        for k, f in enumerate(sorted(gt2.glob(two + '*.tim')), 1):
            thumbs.append(tim(f))
            lines.append(f'{maker}\t{maker} GT2-{k:02d}\t{f.name}')
    check(len(lines) < 2048, 'too many rims')
    (out/'rims.txt').write_text('\n'.join(lines) + '\n', encoding='ascii', newline='\n')
    sheet = Image.new('RGBA', (16*T, (len(lines) + 15)//16*T))
    for i, t in enumerate(thumbs):
        sheet.paste(t, (i % 16*T, i//16*T))
    sheet.save(out/'thumbs.png')
    return first, len(lines)


def add_rows(tables, first, count):
    ids = [u32(tables[29], i) for i in range(0, len(tables[29]), 8)]
    check(ids == sorted(ids) and ids[-1] < 0x90000000, 'table 29')
    # a 3D rim starts at the tyre's face (dish 0); a picture keeps the depth of the disc's own wheels
    tables[29] = tables[29] + b''.join(struct.pack('<I4B', 0x90000000 | n << 17 | s - SIZES[0] << 13, 1, 0, *((0, 0) if n < first else (1, 2)))
                                       for n in range(count) for s in SIZES)
    return tables
