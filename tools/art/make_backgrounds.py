# The dim pictures under the Tuning Shop's signs: our own Blender renders of parts (make_part_pictures.py), and our own icons
# drawn large where there is no render.   make_backgrounds.py <renders folder> <icons.json> <out folder>
import cv2, json, subprocess, sys
import numpy as np
from pathlib import Path
R, ICONS, OUT = Path(sys.argv[1]), json.loads(Path(sys.argv[2]).read_text()), Path(sys.argv[3])
# page: render or icon, width in pixels, centre x, centre y, gain
SHOW = [('ecu', 1500, .56, .55, .55), ('silencer', 1700, .5, .5, .7), ('*brakes', 900, .5, .55, .3), ('head', 1700, .5, .55, .55), ('gears', 1700, .5, .55, .6),
        ('*turbo', 900, .5, .55, .3), ('coilovers', 1600, .5, .58, .6), ('*tires', 900, .5, .55, .3), ('cage', 1600, .5, .58, .55)]
for i, (name, width, cx, cy, gain) in enumerate(SHOW):
    if name[0] == '*':
        svg = OUT / f'{i}.svg'; art = ICONS[name[1:]].replace('#0b0b0d', '#666a70').replace('#f9a71c', '#16181b')
        svg.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080"><rect width="1920" height="1080" fill="#000"/><g transform="translate({1920*cx-width/2} {1080*cy-width/2}) scale({width/100})">{art}</g></svg>')
        subprocess.run(['bash', str(Path(__file__).with_name('shot_tuning.sh')), str(svg), str(OUT / 'big.png')], check=True)
        a = cv2.GaussianBlur(cv2.imread(str(OUT / 'big.png'), 0), (0, 0), 1.5).astype('f4') / 255 * gain / .3
    else:
        p = cv2.imread(str(R / f'{name}.png'), 0); h = width * p.shape[0] // p.shape[1]; p = cv2.resize(p, (width, h), interpolation=cv2.INTER_LANCZOS4).astype('f4') / 255
        p = np.clip((p - .13) / .87, 0, 1) * gain
        y, x = np.mgrid[0:h, 0:width].astype('f4'); e = np.clip(np.minimum(np.minimum(x, width - x) / (width * .16), np.minimum(y, h - y) / (h * .16)), 0, 1); p *= e * e * (3 - 2 * e)
        a = np.zeros((1080, 1920), 'f4'); x0, y0 = int(1920 * cx - width / 2), int(1080 * cy - h / 2)
        sx, sy = max(0, -x0), max(0, -y0); w2, h2 = min(width - sx, 1920 - max(0, x0)), min(h - sy, 1080 - max(0, y0)); a[max(0, y0):max(0, y0) + h2, max(0, x0):max(0, x0) + w2] = p[sy:sy + h2, sx:sx + w2]
    y, x = np.mgrid[0:1080, 0:1920].astype('f4'); x /= 1920; y /= 1080
    v = (1 - .55 * np.clip(np.hypot((x - .5) / .72, (y - .55) / .8) - .45, 0, 1)) * np.clip((y - .02) / .35, .25, 1)
    f = np.clip(a * v, 0, 1) + .022
    cv2.imwrite(str(OUT / f'{i}.png'), np.clip(np.floor(f * 63.75 + .5) * 4, 0, 255).astype('u1'))
