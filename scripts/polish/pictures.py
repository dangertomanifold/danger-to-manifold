#!/usr/bin/env python3
"""Polish lettering for the pictures that have English words painted in them. Finds the English words in a box, takes their size, place and
colours from the picture, wipes them and writes the Polish ones. python3 pictures.py <pictures> <fonts> <out>"""
import sys, os, json, numpy as np, cv2
from PIL import Image, ImageDraw, ImageFont, ImageFilter
SRC, FONTS, OUT = sys.argv[1:4]; os.makedirs(OUT, exist_ok=True)
F = {}
def font(z):
    z = round(z*4)/4
    if z not in F: F[z] = ImageFont.truetype(FONTS+'/LG.ttf', z)
    return F[z]
def width(t, z, sp): return font(z).getlength(t) + sp*(len(t)-1)
def ink(t, z, sp, size, x, base):          # the letters alone, 4 times finer, base = the line they stand on
    k = 4; m = Image.new('L', (size[0]*k, size[1]*k)); d = ImageDraw.Draw(m); f = font(z*k); at = x*k
    for i, c in enumerate(t): d.text((at, base*k), c, font=f, fill=255, anchor='ls'); at += f.getlength(c)+sp*k
    return np.asarray(m.resize(size, Image.LANCZOS), float)/255
def words(im, box, en, pl, align, room=None, dark=False, size=None, flat=False):
    x0, y0, x1, y1 = [int(round(v)) for v in box]; pad = 60; H, W = im.shape[:2]
    a = im[y0:y1, x0:x1].astype(float); lum = a[..., :3].max(2) if not dark else 255-a[..., :3].max(2)
    solid = a[..., 3] > 200
    lum = np.where(solid, lum, 0); back = np.median(lum[solid]) if solid.mean() > .9 else 0
    top = np.percentile(lum[solid], 99.3); hot = lum > back+(top-back)*.55
    ys, xs = np.where(hot)
    if len(ys) < 20: print('  nothing in', en); return
    X0, X1, Y0, Y1 = xs.min()+x0, xs.max()+1+x0, ys.min()+y0, ys.max()+1+y0
    f = font(100); b = f.getbbox(en, anchor='ls'); z = 100*(Y1-Y0)/(b[3]-b[1]); base = Y1-b[3]*z/100; sp = 0 if len(en) < 2 else ((X1-X0)-(f.getbbox(en)[2]-f.getbbox(en)[0])*z/100)/(len(en)-1)
    if abs(sp) > z*.16: print('  spacing', en, round(sp, 1), 'size', round(z, 1), (X0, Y0, X1, Y1)); sp = max(-1, min(sp, z*.1))
    if size: z = size
    rows = []                                # the colour of each row of the letters
    for y in range(Y0-y0, Y1-y0):
        h = hot[y] & (lum[y] >= np.percentile(lum[y][hot[y]], 60) if hot[y].any() else hot[y]); rows.append(np.median(a[y][h][:, :3], 0) if h.any() else None)
    good = [i for i, r in enumerate(rows) if r is not None]; rows = np.array([rows[min(good, key=lambda j: abs(j-i))] for i in range(len(rows))])
    # wipe
    m = cv2.dilate(hot.astype(np.uint8), np.ones((3, 3)), iterations=6 if z > 60 else 4)
    opaque = a[..., 3][m > 0]
    if flat or dark:                         # a plate with one colour from left to right: each row again from what lies beside the words
        m = cv2.dilate(hot.astype(np.uint8), np.ones((3, 3)), iterations=7); n = np.arange(x1-x0)
        for y in range(y0-8, y1+8):
            q = m[min(max(y-y0, 0), y1-y0-1)]; free = q == 0; line = im[y, x0:x1].astype(float)
            if free.sum() > 3 and q.any():
                at = np.where(q > 0)[0]
                for c in range(4):
                    v = cv2.blur(line[free, c].reshape(1, -1), (5, 1))[0]; im[y, at+x0, c] = np.interp(at, n[free], v)
    elif np.median(np.concatenate([a[0, :, 3], a[-1, :, 3]])) > 200:
        big = cv2.inpaint(im[y0-8:y1+8, x0-8:x1+8, :3].copy(), cv2.copyMakeBorder(m, 8, 8, 8, 8, cv2.BORDER_CONSTANT)[:min(H, y1+8)-y0+8], 5, cv2.INPAINT_TELEA) if y0 >= 8 and x1+8 <= W else cv2.inpaint(im[y0:y1, x0:x1, :3].copy(), m, 5, cv2.INPAINT_TELEA)
        im[y0:y1, x0:x1, :3] = big[8:8+y1-y0, 8:8+x1-x0] if big.shape[0] != y1-y0 else big
    else: im[y0:y1, x0:x1] = 0
    # write
    w = width(pl, z, sp); room = room or 1e9
    if w > room: q = max(.0, room/w); sp *= .5; z2 = z*min(1, room/width(pl, z, sp)); base -= (z-z2)*.36; z = z2; w = width(pl, z, sp)
    x = X0 if align == 'l' else X1-w if align == 'r' else (X0+X1)/2-w/2
    ox, oy = max(0, int(x)-pad), max(0, int(base-z)-pad); cw, ch = min(W, int(x+w)+pad)-ox, min(H, int(base+z*.4)+pad)-oy
    g = ink(pl, z, sp, (cw, ch), x-ox, base-oy); part = im[oy:oy+ch, ox:ox+cw].astype(float)
    if not dark:
        sh = cv2.GaussianBlur(cv2.dilate(np.roll(g, (2, 1), (0, 1)), np.ones((3, 3))), (0, 0), 2.2 if z < 60 else 3.5); part = over(part, np.zeros(3), np.clip(sh*1.1, 0, 1)*.85)
    col = np.array([rows[int(np.clip((y+oy-Y0)*(len(rows)-1)/max(1, Y1-Y0-1), 0, len(rows)-1))] for y in range(ch)])[:, None, :]
    part = over(part, col, g); im[oy:oy+ch, ox:ox+cw] = np.clip(part+.5, 0, 255).astype(np.uint8)
def over(p, c, a):
    al = p[..., 3]/255; o = a+al*(1-a); q = np.empty_like(p); q[..., :3] = (np.broadcast_to(c, p[..., :3].shape)*a[..., None]+p[..., :3]*(al*(1-a))[..., None])/np.maximum(o, 1e-6)[..., None]; q[..., 3] = o*255; return q
K = 1920/659.3
def B(l, t, r, b): return (l*K, t*K, r*K, b*K)      # boxes are written in 1/2.912 of a picture's pixels
DAYS = [(B(205, 344, 231, 357), 'DAYS', 'DZIEŃ', 'c')]
CR = lambda t, p: [(B(483, 18, 560, 31), t, p, 'l')]
P = {
 'kHomeHome': DAYS+[(B(482, 18, 520, 31), 'HOME', 'DOM', 'l'), (B(135, 292, 161, 304), 'CARS', 'AUT', 'l'), (B(89, 268, 178, 285), 'GARAGE', 'GARAŻ', 'c'), (B(187, 268, 276, 285), 'UNITS', 'JEDNOSTKI', 'c'), (B(285, 268, 374, 285), 'GAME STATUS', 'STATUS GRY', 'c'), (B(383, 268, 472, 285), 'ACHIEVEMENTS', 'OSIĄGNIĘCIA', 'c', 245), (B(481, 268, 571, 285), 'LICENSER CREDITS', 'LICENCJE', 'c'), (B(390, 292, 466, 304), '45 TO UNLOCK', '45 DO ZDOBYCIA', 'c', 245), (B(488, 292, 564, 304), 'TRADEMARKS', 'ZNAKI TOWAROWE', 'c', 245)],
 'kHomeGarage': DAYS+[(B(381, 18, 420, 31), 'HOME', 'DOM', 'l'), (B(481, 18, 530, 31), 'GARAGE', 'GARAŻ', 'l'), (B(150, 50, 305, 112), 'GARAGE', 'GARAŻ', 'l')],
 'kHomeStatus': DAYS+[(B(381, 18, 420, 31), 'HOME', 'DOM', 'l'), (B(481, 18, 560, 31), 'GAME STATUS', 'STATUS GRY', 'l'), (B(153, 18, 362, 74), 'GAME STATUS', 'STATUS GRY', 'l'), (B(97, 91, 170, 110), 'COMPLETE', 'UKOŃCZONE', 'l', 85*K),
   (B(97, 129, 228, 148), 'PRIZE MONEY TOTAL', 'SUMA NAGRÓD', 'l')]+[(B(97, y-9, r, y+9), e, p, 'l') for y, r, e, p in ((174.5, 176, 'TOTAL RACES', 'WYŚCIGI'), (201, 172, 'TOTAL WINS', 'WYGRANE'), (228, 214, 'AVERAGE WIN RATIO', 'SKUTECZNOŚĆ'),
   (254.7, 206, 'AVERAGE RANKING', 'ŚREDNIE MIEJSCE'), (281.5, 176, 'CARS OWNED', 'AUTA W GARAŻU'), (308.5, 229, 'VALUE OF CARS OWNED', 'WARTOŚĆ AUT'))],
}
for k, n, w in (('North', 'NORTH CITY', 'PÓŁNOC'), ('South', 'SOUTH CITY', 'POŁUDNIE'), ('East', 'EAST CITY', 'WSCHÓD'), ('West', 'WEST CITY', 'ZACHÓD')):
    P['k'+k] = DAYS+[(B(98, 18, 200, 39), n, w, 'l', None, True), (B(476, 18, 536, 30), 'NEW DISTRICT', 'DRUGA DZIELNICA', 'l', 63*K, True)]
    P['k'+k+'2'] = DAYS+[(B(98, 18, 200, 39), n, w, 'l', None, True), (B(186 if k != 'West' else 212, 42, 227 if k != 'West' else 253, 53) if k in ('North', 'West') else B(163, 42, 204, 53), 'DISTRICT 2', 'DZIELNICA 2', 'r', 39*K, True)]
P['kWest2'][2] = (B(212, 42, 253, 53), 'DISTRICT 2', 'DZIELNICA 2', 'r', 40*K, True)
def tests(title, rows): return DAYS+CR('LICENSE', 'LICENCJA')+[(B(88, 48, 236, 85), 'License Test', 'Test na licencję', 'l', 138*K), (B(90, 209, 218, 228), title+' License', {'Super': 'Superlicencja'}.get(title, 'Licencja '+title.replace('International', 'Int.')), 'l'), (B(90, 232, 170, 250), 'Requirements:', 'Wymagania:', 'l'),
   (B(90, 253, 190, 271), 'Pass All 10 Tests' if title != 'Super' else 'Time Trial Tests', 'Zdaj 10 testów' if title != 'Super' else 'Zdaj czasówki', 'l')]+[(B(331, 56.5+i*28.5-10, 640, 56.5+i*28.5+10), e, p, 'l', 318*K, False, None, True) for i, (e, p) in enumerate(rows) if p]
T = lambda s: [tuple(l.split('|')) if '|' in l else (l, '') for l in s.strip().split('\n')]
P['kLicB'] = tests('Standard B', T('''Start, Acceleration, & Braking 1|Start, gaz i hamowanie 1
Start, Acceleration, & Braking 2|Start, gaz i hamowanie 2
Start, Acceleration, & Braking 3|Start, gaz i hamowanie 3
Circle Track 1: Acceleration Basics|Tor kołowy 1: podstawy gazu
Circle Track 2: Acceleration Basics|Tor kołowy 2: podstawy gazu
Basics of Cornering 1|Podstawy zakrętów 1
Basics of Cornering 2|Podstawy zakrętów 2
Basics of Cornering 3|Podstawy zakrętów 3
Basics of Cornering 4: S-turn|Podstawy zakrętów 4: esowanie
Basics of Cornering 5: S-turn|Podstawy zakrętów 5: esowanie'''))
P['kLicA'] = tests('Standard A', T('''High-speed Braking|Hamowanie z dużej prędkości
Cornering & Braking|Zakręt i hamowanie
Intermediate Cornering 1: FF Car|Zakręty, poziom 2, nr 1: auto FF
Intermediate Cornering 2: FR Car|Zakręty, poziom 2, nr 2: auto FR
Intermediate Cornering 3: FF Car|Zakręty, poziom 2, nr 3: auto FF
Intermediate Cornering 4: FR Car|Zakręty, poziom 2, nr 4: auto FR
Applied Cornering 1: S-turn|Zakręty w praktyce 1: esowanie
Applied Cornering 2: S-turn|Zakręty w praktyce 2: esowanie
Applied Cornering 3: Sharp Turn|Zakręty w praktyce 3: ostry zakręt
Applied Cornering 4: Sharp Turn|Zakręty w praktyce 4: ostry zakręt'''))
P['kLicIc'] = tests('International C', T('''Advanced Cornering: J-turn 1|Trudne zakręty: nawrót 1
Advanced Cornering: J-turn 2|Trudne zakręty: nawrót 2
Multiple Corners 1: Open|Seria zakrętów 1: otwarte
Multiple Corners 2: Blind|Seria zakrętów 2: ślepe
Practical Cornering 1: Red Rock Valley|Zakręty na torze 1: Red Rock Valley
Practical Cornering 2: Red Rock Valley|Zakręty na torze 2: Red Rock Valley
Practical Cornering 3: Midfield Raceway|Zakręty na torze 3: Midfield Raceway
Practical Cornering 4: Midfield Raceway|Zakręty na torze 4: Midfield Raceway
Practical Cornering 5: Rome Circuit|Zakręty na torze 5: Rome Circuit
Practical Cornering 6: Seattle Circuit|Zakręty na torze 6: Seattle Circuit'''))
P['kLicIb'] = tests('International B', T('''Rally Techniques 1: Smokey Mt. North|Technika rajdowa 1: Smokey Mt. North
Rally Techniques 2: Tahiti Dirt R3|Technika rajdowa 2: Tahiti Dirt R3
Oversteer 1: FWD|Nadsterowność 1: FWD
Oversteer 2: RWD|Nadsterowność 2: RWD
Multiple Corners 3|Seria zakrętów 3
Low-speed Slalom|Wolny slalom
Multiple Corners 4|Seria zakrętów 4
High-speed Slalom|Szybki slalom
Practical Cornering 7: Red Rock Valley|Zakręty na torze 7: Red Rock Valley
Practical Cornering 8: Laguna Seca|Zakręty na torze 8: Laguna Seca'''))
P['kLicIa'] = tests('International A', T('''Circle Track 3: Oversteer|Tor kołowy 3: nadsterowność
Super Fast Corners 1|Bardzo szybkie zakręty 1
Practical Cornering 9: Apricot Hill|Zakręty na torze 9: Apricot Hill
Rally Techniques 3: Smokey Mt. North|Technika rajdowa 3: Smokey Mt. North
Hill Climbing Techniques|Technika podjazdu
Downhill Techniques|Technika zjazdu
Practical Cornering 10: Rome Circuit|Zakręty na torze 10: Rome Circuit
Practical Cornering 11: Midfield Raceway|Zakręty na torze 11: Midfield Raceway
Practical Cornering 12: Laguna Seca|Zakręty na torze 12: Laguna Seca
Super Fast Corners 2|Bardzo szybkie zakręty 2'''))
P['kLicS'] = tests('Super', [])
P['kLicSuper'] = DAYS+CR('LICENSE', 'LICENCJA')+[(B(86, 48, 270, 93), 'License Test', 'Test na licencję', 'l', 174*K), (B(262, 262, 396, 295), 'Super License', 'Superlicencja', 'c')]
P['kLicIndex'] = DAYS+CR('LICENSE', 'LICENCJA')+[(B(86, 50, 270, 93), 'License Test', 'Test na licencję', 'l', 174*K), (B(304, 50, 436, 69), 'Get Your Licenses Here', 'Tu zdobywasz licencje', 'l'), (B(304, 73, 400, 96), 'For Race Entry.', 'na wyścigi.', 'l')]+[
   (B(x-55, y-8.5, x+55, y+8.5), e, p, 'c') for x, y, e, p in ((171, 186, 'Standard B Class', 'Standard B'), (329, 186, 'Standard A Class', 'Standard A'), (487, 186, 'Super License', 'Superlicencja'), (171, 299, 'International C Class', 'Międzynarodowa C'), (329, 299, 'International B Class', 'Międzynarodowa B'), (487, 299, 'International A Class', 'Międzynarodowa A'))]
# the tuning shop's signs
def crumb(e, p): return DAYS+[(B(341, 20.5, 400, 31.5), 'SHOP', 'SKLEP', 'l', None, False, None, True), (B(423, 20.5, 482, 31.5), 'TUNE UP', 'TUNING', 'l', None, False, None, True), (B(501, 20.5, 640, 31.5), e, p, 'l', None, False, None, True), (B(291, 106, 420, 126), e, p, 'l'), (B(293.5, 134, 405, 146), 'PARTS LINEUP', 'CZĘŚCI', 'l', None, False, None, True)]
def rows(*r): return [(B(l-2, y-13, l+185, y+13), e, p, 'l') for l, y, e, p in r]
P['kSigns0'] = DAYS+[(B(421, 20.5, 480, 31.5), 'SHOP', 'SKLEP', 'l', None, False, None, True), (B(501, 20.5, 600, 31.5), 'TUNE UP', 'TUNING', 'l', None, False, None, True), (B(270, 104, 388, 116), 'PARTS LINEUP', 'CZĘŚCI', 'c', None, False, None, True), (B(311, 307, 364, 319), 'SERVICE', 'SERWIS', 'l', None, True)]+[(B(x-40, y-8, x+40, y+13), e, p, 'c') for x, y, e, p in
   ((158, 196, 'INTAKE', 'DOLOT'), (243.8, 196, 'EXHAUST', 'WYDECH'), (329.7, 196, 'BRAKES', 'HAMULCE'), (415.5, 196, 'ENGINE', 'SILNIK'), (501.4, 196, 'DRIVETRAIN', 'NAPĘD'), (243.8, 282.5, 'SUSPENSION', 'ZAWIESZENIE'), (329.7, 282.5, 'TIRES', 'OPONY'), (415.5, 282.5, 'ELECTRONICS', 'ELEKTRONIKA'), (501.4, 282.5, 'OTHERS', 'INNE'))]
P['kSigns1'] = crumb('EXHAUST', 'WYDECH')+rows((253, 192.5, 'HEADERS & EXHAUST', 'KOLEKTORY I WYDECH'))
P['kSigns2'] = crumb('BRAKES', 'HAMULCE')+rows((253, 192.5, 'BRAKES', 'HAMULCE'), (253, 223.8, 'BRAKE BALANCE CONTROLLER', 'KOREKTOR HAMULCÓW'))
P['kSigns3'] = crumb('ENGINE', 'SILNIK')+rows((160.5, 194, 'FORGED INTERNALS', 'KUTY DÓŁ'), (160.5, 225.5, 'PORT & POLISH', 'PORTING GŁOWICY'), (160.5, 257, 'FUEL', 'PALIWO'), (160.5, 289, 'TIMING KIT', 'ROZRZĄD'), (373.5, 194, 'NA TUNE-UP', 'WOLNOSSĄCE'), (373.5, 225.5, 'DISPLACEMENT', 'POJEMNOŚĆ'), (373.5, 257, 'IGNITION', 'ZAPŁON'), (373.5, 289, 'WATER PUMP', 'POMPA WODY'))
P['kSigns4'] = crumb('DRIVETRAIN', 'NAPĘD')+rows((160.5, 194, 'TRANSMISSION', 'SKRZYNIA'), (160.5, 225.5, 'CLUTCH', 'SPRZĘGŁO'), (160.5, 257, 'FOR PROFESSIONALS', 'DLA ZAWODOWCÓW'), (373.5, 194, 'FLYWHEEL', 'KOŁO ZAMACHOWE'), (373.5, 225.5, 'DRIVESHAFT', 'WAŁ NAPĘDOWY'))
P['kSigns5'] = [q for q in crumb('TURBO', 'TURBO') if q[1] != 'TURBO']+rows((253, 192, 'TURBO KITS', 'ZESTAWY TURBO'))
P['kSigns6'] = crumb('SUSPENSION', 'ZAWIESZENIE')+rows((253, 192, 'SUSPENSION KITS', 'ZESTAWY ZAWIESZENIA'), (253, 223.5, 'FOR PROFESSIONALS', 'DLA ZAWODOWCÓW'))
P['kSigns7'] = crumb('TIRES', 'OPONY')+rows((253, 192, 'SPORTS TIRES', 'SPORTOWE'), (253, 220.7, 'RACING SLICK TIRES', 'WYŚCIGOWE SLICKI'), (253, 249.6, 'DIRT RACING TIRES', 'SZUTROWE'), (253, 278.4, 'FOR PROFESSIONALS', 'DLA ZAWODOWCÓW'))
P['kSigns8'] = crumb('OTHERS', 'INNE')+rows((253, 192, 'WEIGHT REDUCTION', 'ODCHUDZANIE'), (253, 223.5, 'RACING MODIFICATION', 'WYŚCIGOWE NADWOZIE'))
def home(im):                               # "My Home": its letters stand at different heights
    x0, y0, x1, y1 = [int(v) for v in B(252, 24, 400, 156)]; a = im[y0:y1, x0:x1]; hot = a[..., :3].min(2) > 90; hot[:int(50*K+4), int(100*K):] = False   # not the house
    m = cv2.dilate(hot.astype(np.uint8), np.ones((3, 3)), iterations=9); m[:int(53*K), int(101*K):] = 0; a[..., :3] = cv2.inpaint(a[..., :3].copy(), m, 7, cv2.INPAINT_TELEA)
    def put(t, x, y, z):
        cw, ch = 330, 330; ox, oy = int(x)-40, int(y)-220; g = ink(t, z, 0, (cw, ch), x-ox, y-oy); part = im[oy:oy+ch, ox:ox+cw].astype(float)
        part = over(part, np.zeros(3), np.clip(cv2.GaussianBlur(cv2.dilate(np.roll(g, (3, 2), (0, 1)), np.ones((5, 5))), (0, 0), 4), 0, 1)*.8)
        col = np.interp(np.arange(ch), [220-z*.72, 220], [250, 185])[:, None, None]*np.ones(3); im[oy:oy+ch, ox:ox+cw] = np.clip(over(part, col, g)+.5, 0, 255).astype(np.uint8)
    for t, x, y, z in (('M', 262, 82, 66), ('ó', 290, 88, 58), ('j', 309, 82, 62), ('d', 281, 143, 64), ('o', 306, 151, 58), ('m', 330, 141, 64)): put(t, x*K, y*K, z*K)
only = sys.argv[4:]
for n, specs in P.items():
    if only and n not in only: continue
    im = np.array(Image.open(f'{SRC}/{n}.png').convert('RGBA')); print(n)
    for q in specs: words(im, *q[:4], *(q[4:]))
    if n == 'kHomeHome': home(im)
    Image.fromarray(im).save(f'{OUT}/{n}.png')
