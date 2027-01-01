"""Gives an installed GT4 expansion the parts, prices, dealers and wheels of the game. Run after a conversion, and again
after an update that brings a new finish-gt4-data.version; the tables of the conversion are kept, so a second run starts from them.

Everything of the discs is read from the player's own copies: the parts of GT4's cars from its SpecDB (prices, gains, stages),
the aftermarket wheels from GT4's and GT2's files. db/gt4-parts.json holds only our own numbers and names.
Rows are only ever appended: a saved game keeps row numbers.
  python finish_gt4_data.py --runtime <data> --tool <gt4specdbexport> [--iso <GT4 image>]
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

from build_gt4_expansion import SIZES, SPEC_TABLES, gtdt, pack, put, u16, u32

ROOT = Path(__file__).resolve().parents[1]
CARPARAM = Path('expansions/gt4/assets/carparam')
KEEP = ('id', 'name', 'label', 'code', 'maker', 'makerName', 'year', 'mass', 'drive', 'gears', 'price', 'height', 'width')

# ---------------------------------------------------------------- GT4's parts

# SpecDB table: the prefix of its labels, "<prefix>_<car>_<letter>"
TABLES = dict(BRAKE='br', BRAKECONTROLLER='bc', CLUTCH='cl', COMPUTER='co', DISPLACEMENT='ds', ENGINEBALANCE='eb', FLYWHEEL='fw',
              FRONTTIRE='ft', GEAR='ge', INTERCOOLER='ic', LIGHTWEIGHT='lw', LSD='ls', MUFFLER='mu', NATUNE='nt', PORTPOLISH='pp',
              PROPELLERSHAFT='ps', SUSPENSION='su', TURBINEKIT='tk')
# Carburettors and mechanical injection: no computer to buy. The same list as dyno::Carburettor in the game.
CARBURETTOR = {21, 27, 28, 31, 36, 41, 43, 52, 69, 127, 131, 135, 136, 150, 156, 167, 170, 173, 179, 279, 295, 315, 352, 354, 366,
               380, 387, 533, 567, 573, 576, 582, 594, 598, 604, 650, 651, 657, 662, 663, 665, 671, 679, 682, 691, 692, 693, 699,
               704, 706, 711, 712, 713, 714, 725, 731, 763, 786, 800, 817, 818, 836, 837, 851, 875, 876, 924, 935, 936, 937, 948,
               960, 1044}
OPEN = '66000000000000000000'
LSD = {1: '6d0a0a0a282828000000', 2: '6d0a0a0a282828282828', 3: '6d0a0a0a282828141414', 4: '6d0a053c28053c14053c'}


def check(ok, what):
    if not ok:
        raise ValueError(what)


def encode(parts, head):
    b = bytearray(head[:6] + struct.pack('<H', len(parts)) + bytes(8*len(parts)))
    for i, p in enumerate(parts):
        put(b, 8 + i*8, len(b), 'I')
        put(b, 12 + i*8, len(p), 'I')
        b.extend(p)
    return bytes(b)


def load_parts(tables):
    parts = {}
    for t, prefix in TABLES.items():
        for r in json.loads((tables/f'{t}.json').read_text(encoding='utf-8'))['rows']:
            m = re.match(rf'{prefix}[_-](.+)_([a-z])$', r['label'])
            if m:
                parts.setdefault(m[1], {}).setdefault(t, {})[m[2]] = bytes.fromhex(r['hex'])
    return parts


def money(v):
    return v if v & 0xFF else v + 50  # the game takes a price with an empty low byte for "not sold"


def gain(b, at):
    v = u16(b, at) - 100
    check(v >= 0, 'power gain')
    return min(v, 254)  # only three kits of the old Fiat 500 have more


def add_parts(raw, cars, parts):
    before = gtdt(raw)
    T = [bytearray(t) for t in before]
    index = [{} for _ in T]
    for t in SPEC_TABLES:
        for at in range(0, len(T[t]), SIZES[t]):
            index[t].setdefault(u32(T[t], at), []).append(at)

    def rows(t, car):
        return [bytes(T[t][at:at + SIZES[t]]) for at in index[t].get(car, [])]

    where = {u32(T[30], at): at for at in range(0, len(T[30]), 72)}
    disc = [u32(T[13], at) for at in range(0, len(T[13]), 16)
            if len(rows(18, u32(T[13], at))) == 4 and len(rows(22, u32(T[13], at))) >= 7]

    def stage(t, car, n):
        return next((r for r in rows(t, car) if r[4 if t == 23 else 8] == n), None)

    for c in cars:
        car, donor, own = pack(c['id']), pack(c['donor']), parts.get(c['label'], {})

        def stock(t):
            at = u16(T[30], where[car] + 4 + 2*SPEC_TABLES.index(t))*SIZES[t]
            return bytes(T[t][at:at + SIZES[t]])

        def add(t, price, body):
            r = struct.pack('<II', car, money(price)) + bytes(body)
            check(len(r) == SIZES[t], f'row of table {t}: {len(r)}')
            T[t].extend(r)

        def sold(t, price, at):
            return [r for k, r in sorted(own.get(t, {}).items()) if k != 'a' and r[at] and price(r)]

        def template(t, n):  # GT2's race cars sell nothing: a car with the same drive and the nearest springs
            if stage(t, donor, n) and stage(t, donor, 0):
                return stage(t, donor, n), stage(t, donor, 0)
            mine, drive = stock(18), stock(13)[8]
            best = min((d for d in disc if stage(t, d, n) and stage(t, d, 0) and (rows(13, d)[0][8] == drive or drive > 2)),
                       key=lambda d: abs(stage(18, d, 0)[31] - mine[31]) + abs(stage(18, d, 0)[34] - mine[34]))
            return stage(t, best, n), stage(t, best, 0)

        at0, at2, at4 = (lambda r: u16(r, 0)), (lambda r: u16(r, 2)), (lambda r: u16(r, 4))
        for r in sold('BRAKE', at0, 2)[:1]:
            new, old = template(0, 1)
            mine = stock(0)
            add(0, u16(r, 0), [1, *(min(255, mine[9 + k] + max(8, new[9 + k] - old[9 + k])) for k in (0, 1)), mine[11]])
        for r in sold('BRAKECONTROLLER', at0, 2)[:1]:
            add(1, u16(r, 0), bytes.fromhex('01180af00c180af0'))
        for r in sold('CLUTCH', at0, 2):
            add(15, u16(r, 0), [r[2], r[4], r[3], r[5], r[6], r[7], 0, 0])
        for r in sold('FLYWHEEL', at0, 2):
            add(14, u16(r, 0), [r[2], r[4], r[3], r[5]])
        for r in sold('PROPELLERSHAFT', at0, 2):
            add(16, u16(r, 0), [r[2], r[3], r[4], r[5]])
        for r in sold('LIGHTWEIGHT', at2, 4):
            add(4, u16(r, 2), struct.pack('<HBB', u16(r, 0), r[5], r[4]))
        for t, name in ((7, 'PORTPOLISH'), (9, 'DISPLACEMENT'), (10, 'COMPUTER'), (19, 'INTERCOOLER'), (20, 'MUFFLER')):
            if name == 'COMPUTER' and int(c['id'][1:]) in CARBURETTOR:
                continue
            for r in sold(name, at4, 6):
                add(t, u16(r, 4), [r[6], gain(r, 0), 0, 0])
        for r in sold('ENGINEBALANCE', at4, 6):
            add(8, u16(r, 4), [r[6], r[7], r[8], gain(r, 0)])
        for r in sold('NATUNE', lambda r: u32(r, 0), 8):
            add(11, u32(r, 0), [r[8], r[9], r[10], gain(r, 4)])
        kits = {r[8]: r for r in sold('TURBINEKIT', lambda r: u32(r, 0), 8)}
        special = kits.pop(5, None)  # GT4 has a fifth kit, GT2 four places
        if special and 4 not in kits and gain(special, 4) > max([gain(r, 4) for r in kits.values()] or [0]):
            kits[4] = special
        for n, r in sorted(kits.items()):
            add(12, u32(r, 0), [n, *r[9:18], gain(r, 4), r[6]])
        turbo = own.get('TURBINEKIT', {}).get('a')
        if turbo and turbo[9]:  # the factory turbo: its lag and gauge; the engine's curve already has the power
            T[12].extend(struct.pack('<II', car, 0) + bytes([0, *turbo[9:16], 0, 0, 0, 100]))
            put(T[30], where[car] + 4 + 2*SPEC_TABLES.index(12), len(T[12])//20 - 1)
        for r in sold('GEAR', lambda r: u16(r, 0x20), 0x22):
            low, high, now = (u16(r, o) for o in (0x18, 0x1A, 0x1C))
            final = (now, high, low) if r[0x22] == 3 else (now, now, now)
            add(17, u16(r, 0x20), bytes([r[0x22], stock(17)[9]]) + struct.pack('<8h3H', *[-1]*8, *final)
                + bytes([1, r[0x28], r[0x26], r[0x27]]))
        for r in sold('SUSPENSION', lambda r: u16(r, 0x0C), 0x0E):
            n = r[0x0E]
            if n > 3:
                continue
            b = bytearray(template(18, n)[0][8:])
            for o, k in ((19, 0), (22, 6)):  # ride height: min, max, now
                b[o - 8:o - 5] = bytes(min(255, u16(r, k + 2*j)) for j in range(3))
            b[21:27] = r[0x34:0x3A]  # springs
            add(18, u16(r, 0x0C), b)
        for r in sold('LSD', at0, 2):
            n = r[2]
            front, rear = r[3] == 0x6D, r[15] == 0x6D
            if n == 5:
                a, b = '6d0f053c28053c14053c', '791e1e82000000000000'
            elif n in LSD and (front or rear):
                a, b = LSD[n] if front else OPEN, LSD[n] if rear else OPEN
            else:
                continue
            add(21, u16(r, 0), bytes([n, 0, 0, 0]) + bytes.fromhex(a + b))
        if len(own.get('FRONTTIRE', {})) > 1:  # GT2's own tyres; the game uses one row number for both tables
            check(len(T[22])//16 == len(T[23])//12, 'front and rear tyre rows are not paired')
            for n in range(1, 8):
                f, r = stage(22, donor, n), stage(23, donor, n)
                if n == 7 and 'l' not in own['FRONTTIRE']:
                    continue
                if not f:
                    f = bytearray(stage(22, disc[0], n) or stage(22, next(d for d in disc if stage(22, d, 7)), 7))
                    r = bytearray(struct.pack('<IBBHHH', 0, n, 0, 0, u16(f, 12) + 1, 0))
                    put(f, 10, u16(stock(22), 10))
                    put(r, 6, u16(stock(23), 6))
                add(22, u32(f, 4), f[8:])
                r = bytearray(r)
                put(r, 0, car, 'I')
                T[23].extend(r)
    for t in range(30):
        check(len(T[t])//SIZES[t] < 65536 and T[t][:len(before[t])] == before[t], f'table {t} is not append-only')
    return encode(T, raw)


# ---------------------------------------------------------------- prices in dollars

# The formula of src/gt2formats/part_prices.h: a base price by stage times the class of the car.
ANY_CAR = 0x01041041
BASE = {  # table: (the byte with the stage, {stage: price})
    0: (8, {1: 2800}), 1: (8, {1: 1300}), 4: (11, {1: 500, 2: 3500, 3: 8000}), 5: (14, {1: 12000, 2: 12000, 3: 12000}),
    7: (8, {1: 1500}), 8: (8, {1: 4500}), 9: (8, {1: 6000, 2: 9000}), 10: (8, {1: 800}), 11: (8, {1: 900, 2: 2500, 3: 10000}),
    12: (8, {1: 2500, 2: 4800, 3: 8800, 4: 15800}), 14: (8, {1: 400, 2: 550, 3: 800}), 15: (8, {1: 700, 2: 1000, 3: 1800}),
    16: (8, {1: 1500}), 17: (8, {1: 2500, 2: 5000, 3: 10000}), 18: (8, {1: 400, 2: 1300, 3: 3000}), 19: (8, {1: 700, 2: 1400}),
    20: (8, {1: 600, 2: 1500, 3: 3000}), 21: (8, {1: 1300, 2: 1600, 3: 1600, 4: 2000, 5: 4000}),
    22: (8, {1: 900, 2: 2000, 3: 2100, 4: 2300, 5: 2600, 6: 700, 7: 1400}), 27: (8, {1: 1500}), 28: (8, {1: 1000})}


def price(base, car_price):
    return money(int(base*min(2.5, max(.5, (car_price/57000)**.4))/50 + .5)*50)


def reprice(raw):
    T = gtdt(raw)
    cars = {u32(T[30], i): u32(T[30], i + 0x44) for i in range(0, len(T[30]), 72)}
    cars[ANY_CAR] = 57000
    for t, (stage, base) in BASE.items():
        for at in range(0, len(T[t]), SIZES[t]):
            car = u32(T[t], at)
            if car in cars and u32(T[t], at + 4):  # a stock part has no price
                put(T[t], at + 4, price(base[T[t][at + stage]], cars[car]), 'I')
    return encode(T, raw)


# ---------------------------------------------------------------- our gains and kits

def apply_ours(raw, untouched, ours):
    """The gains of real parts, and the kits the discs do not have. `untouched`: the tables before the new prices; an added
    row is a copy of one of them with other bytes."""
    T, source = gtdt(raw), gtdt(untouched)
    for t, table in ours.items():
        t = int(t)
        S = SIZES[t]
        rows = [bytes(source[t][i:i + S]) for i in range(0, len(source[t]), S)]
        if len(rows) != table['rows'] or hashlib.sha256(b''.join(r[:4] for r in rows)).hexdigest()[:16] != table['ids']:
            return None  # the tables of another disc
        for o, pairs in table['set'].items():
            for k, v in zip(pairs[::2], pairs[1::2]):
                T[t][k*S + int(o)] = v
        for k, car, other in table['add']:
            r = bytearray(rows[k])
            put(r, 0, car, 'I')
            for o, v in other:
                r[o] = v
            T[t].extend(r)
    return encode(T, raw)


# ---------------------------------------------------------------- files

def showroom(cars, ours):
    twins = ours.get('twins', {})  # the disc has the same car: its dealer offers only one of them
    parts = [dict(car=car, kind=kind, name=name, text=text, **({'picture': picture} if picture else {}))
             for kind, name, text, picture, those in ours['parts'] for car in those.split()]
    return {'format': 'gt2-car-expansion', 'version': 1, 'title': 'Danger to Manifold', 'dyno': 1, 'origin': 'GT4', 'fuelApart': 1,
            'cars': [{**{k: c[k] for k in KEEP}, **({'twin': twins[c['id']]} if c['id'] in twins else {})} for c in cars], 'parts': parts, 'dealers': ours['dealers'], 'districts': ours['districts']}


def extract_gt4(iso, output):
    """GT4's labels and the wheels of its shop, straight from the player's image."""
    from gt4_iso import inventory
    from gt4_sources import for_toc
    from import_gt4_models import extract
    profiles = json.loads((ROOT/'scripts/gt4_profiles.json').read_text(encoding='utf-8'))
    with iso.open('rb') as stream:
        index = inventory(stream)
        disc = for_toc(profiles, index['toc_fingerprint_sha256'])
        check(disc is not None, 'unsupported GT4 disc')
        specdb = f"specdb/{disc['specdb']}/"
        for entry in index['entries']:
            path = entry['path']
            if not entry['kind'] or not path.startswith((specdb, 'wheel/menu/')):
                continue
            target = (output/path).resolve()
            check(target.is_relative_to(output.resolve()), 'unsafe path on the disc')
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(extract(stream, entry))
    return output/specdb, output/'wheel/menu'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--runtime', type=Path, required=True)
    p.add_argument('--tool', type=Path, required=True)
    p.add_argument('--iso', type=Path)
    p.add_argument('--specdb', type=Path, help='Tables with their labels, in place of the image')
    p.add_argument('--wheels', type=Path, help="GT4's wheel/menu folder, in place of the image")
    p.add_argument('--states', type=Path, help='Also write the steps before our own numbers (for db/gt4-parts.json)')
    a = p.parse_args()
    game = a.runtime/'simulation'
    live, base = game/CARPARAM, game/'gt4-converted'
    check((live/'gt4_expansion.json').is_file(), 'the GT4 data is not installed')
    names = ['gt4_expansion.json'] + [f'{loc}_gtmode_data.dat.gz' for loc in ('usa', 'eng') if (live/f'{loc}_gtmode_data.dat.gz').is_file()]
    fresh = 'chassis' in json.loads((live/names[0]).read_text(encoding='utf-8'))['cars'][0]
    if fresh:  # a new conversion: keep its tables
        half = base.with_name(base.name + '.new')
        shutil.rmtree(half, ignore_errors=True)
        half.mkdir(parents=True)
        for n in names:
            shutil.copyfile(live/n, half/n)
        shutil.rmtree(base, ignore_errors=True)
        half.rename(base)
    check(all((base/n).is_file() for n in names), 'the tables of the conversion are missing')
    cars = json.loads((base/names[0]).read_text(encoding='utf-8'))['cars']
    ours = json.loads((ROOT/'db/gt4-parts.json').read_text(encoding='utf-8'))
    with tempfile.TemporaryDirectory(prefix='finish-', dir=game, ignore_cleanup_errors=True) as work:
        work = Path(work)
        specdb, wheels = a.specdb, a.wheels
        if not specdb:
            check(a.iso and a.iso.is_file(), 'the GT4 disc image is needed once more')
            print('== Reading parts data from the GT4 disc', flush=True)
            specdb, wheels = extract_gt4(a.iso, work/'disc')
        if any(specdb.glob('*.dbt')):
            subprocess.run([str(a.tool.resolve()), str(specdb), str(work/'specdb')], check=True)
            specdb = work/'specdb'
        parts = load_parts(specdb)
        check(all(c['label'] in parts for c in cars), 'cars without a list of parts')
        out = work/'carparam'
        out.mkdir()
        print('== Adding tuning parts and prices', flush=True)
        tables = {}
        for n in names[1:]:
            first = add_parts((base/n).read_bytes(), cars, parts)
            priced = reprice(first)
            if a.states:
                for step, data in (('parts', first), ('prices', priced)):
                    (a.states/step/'assets/carparam').mkdir(parents=True, exist_ok=True)
                    (a.states/step/'assets/carparam'/n).write_bytes(data)
            done = apply_ours(priced, first, ours['tables'][n[:3]])
            if done is None:
                print(f'{n}: another disc, its own gains stay', flush=True)
            tables[n] = done or priced
        if wheels and wheels.is_dir():
            from build_gt4_rims import add_rows, build
            print('== Adding wheels', flush=True)
            first, count = build(wheels, game/'assets/carwheel', out/'rims')
            tables = {n: encode(add_rows(gtdt(b), first, count), b) for n, b in tables.items()}
        for n, b in tables.items():
            (out/n).write_bytes(b)
        if (game/'assets/gtmenu/commonpic.dat').is_file():
            from gt2_part_pictures import build
            print('== Adding part pictures', flush=True)
            build(game/'assets/gtmenu', out/'parts')
        for d in ours['districts']:  # the game draws these maps itself; the entry of the menu has to be there
            f = out/Path(d['picture']).relative_to('carparam')
            f.parent.mkdir(exist_ok=True)
            f.write_bytes(b'GTMP'.ljust(0x5000, b'\0'))
        (out/names[0]).write_text(json.dumps(showroom(cars, ours), separators=(',', ':')), encoding='utf-8')
        print('== Saving', flush=True)
        for folder in [f for f in out.iterdir() if f.is_dir()]:
            shutil.rmtree(live/folder.name, ignore_errors=True)
            shutil.move(folder, live/folder.name)
        for n in [*names[1:], names[0]]:  # the list of cars last: until then a run starts from a full conversion
            os.replace(out/n, live/n)
    if not a.specdb:
        from repaint_gt4 import repaint
        repaint(a.runtime/'modelsets/gt4', a.iso, a.tool.resolve().with_name('gt4nativemetadata' + a.tool.suffix), a.runtime)
    print('== Done', flush=True)


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        print(f'finish_gt4_data: {error}', file=sys.stderr)
        raise SystemExit(1)
