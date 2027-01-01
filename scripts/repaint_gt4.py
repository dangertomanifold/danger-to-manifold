"""Gives the installed GT4 cars all of their colours, without converting the discs again.

Up to version 0.9.9 the converter left an added GT4 car with its first colour and offered it twice, the second time with
the sample of another one: a white square, and the car stayed red. Only the colours (native-v16/<car>/paints*) are
written; a car that is done is marked by the version in its paints.json.gz, so an interrupted run goes on where it was.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import tempfile

import numpy as np
from PIL import Image

from build_gt4_native import (DEFAULT_MATERIAL, MAX_PAINTS, PALETTE_VERSION, build_palette, decode_texture, read_draws, write)
from gt4_jobs import default_workers, run_jobs

ROOT = Path(__file__).resolve().parents[1]


def load(path):
    return json.loads(gzip.decompress(path.read_bytes()))


def save(folder, colours):
    write(folder/'paints.json.gz', {'format': 'gt4-native-paints', 'version': PALETTE_VERSION, 'colors': colours})
    used = {Path(p).name for c in colours for p in c['images'].values()}
    for old in (folder/'paints').glob('*.delta.gz'):
        if old.name not in used:
            old.unlink(missing_ok=True)


def without_the_double(colours):
    """The colours that are there, without the unpainted body; its sample is the right one for paint 0."""
    plain = next((c for c in colours if c['sourceColor'] < 0), None)
    rest = [c for c in colours if c['sourceColor'] >= 0]
    if plain:
        if rest and rest[0]['sourceColor'] == 0:
            if not rest[0]['images']:
                rest[0]['chip'] = plain['chip']
        else:
            rest.insert(0, dict(plain, sourceColor=0))
    return rest


def matches(a, parent, body, colours, meta, draws):
    """Whether these draws are the installed body, and what a palette needs to know about its textures."""
    names = [m['name'] for m in body['materials']]
    mats = meta['materials'][0]
    if names != [f"native-{d['shape']}-{d['packet']}" for d, _ in draws]:
        return None
    plain = next((c for c in colours if c['sourceColor'] < 0), None)
    if plain and plain['materials'] != [mats[d['material']] if 0 <= d['material'] < len(mats) else DEFAULT_MATERIAL for d, _ in draws]:
        return None
    files = {i['extras']['paintKey']: i['uri'] for i in body['images']}
    addressing, images, hashes = {}, {}, {}
    for d, _ in draws:
        key = d['texset'], d['texture']
        if key[1] < 0 or key in images:
            continue
        name = f'textures/{key[0]}.{key[1]}.png'
        address, alpha = d['address'], d['textureAlpha']
        image = np.asarray(decode_texture(meta['folder']/f'{key[0]}.{key[1]}.rgba', address, alpha))
        if name not in files:
            return None
        with Image.open(a.pack/'native-v16'/parent/files[name]) as there:
            if not np.array_equal(np.asarray(there.convert('RGBA')), image):
                return None
        addressing[key], images[key] = (address, alpha), image
        hashes[key] = hashlib.sha256(np.ascontiguousarray(image).tobytes()).hexdigest()
    return addressing, images, hashes


def build(job, a):
    parent, entry, folders = job
    folder = a.pack/'native-v16'/parent
    colours = load(folder/'paints.json.gz')['colors']
    body = load(folder/'body.gltf.gz')
    from import_gt4_models import extract
    code = entry['gt4Model']
    work = a.output/'cars'/parent
    reason = 'not on the disc'
    try:
        # read_draws wants the disc's folders: every version of this car, and nothing else
        mine = argparse.Namespace(**{**vars(a), 'vol': work/'vol', 'output': work})
        with a.iso.open('rb') as stream:
            for path, item in a.files.get(code, {}).items():
                target = mine.vol/path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(extract(stream, item))
        for directory in folders:
            raw = mine.vol/'car'/directory/code
            if not raw.is_file():
                continue
            shutil.rmtree(work/'decode', ignore_errors=True)
            try:
                _, native, meta, draws, _, _ = read_draws(mine, parent, entry, raw, MAX_PAINTS)
                meta['folder'] = native
                same = matches(a, parent, body, colours, meta, draws)
                if same:
                    palette = build_palette(parent, meta, native, folder, MAX_PAINTS, draws, *same)
                    save(folder, palette)
                    return {'parent': parent, 'colours': len(palette), 'reason': ''}
                reason = 'another body'
            except (ValueError, RuntimeError, KeyError, IndexError) as error:
                reason = str(error)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    colours = without_the_double(colours)
    save(folder, colours)
    return {'parent': parent, 'colours': len(colours), 'reason': reason}


def repaint(pack, iso, tool, scratch, workers=None):
    from gt4_iso import inventory
    from gt4_sources import for_toc
    pack = pack.resolve()
    cars = json.loads((pack/'manifest.json').read_text(encoding='utf-8'))['cars']
    index = json.loads((pack/'native-v16/manifest.json').read_text(encoding='utf-8'))['cars']
    models = {}
    for car, entry in cars.items():
        if car in index:
            model = models.setdefault(Path(index[car]).parent.as_posix(), [entry, False])
            model[1] |= bool(entry.get('required'))
    waiting = {}
    for parent, (entry, added) in models.items():
        folder = pack/'native-v16'/parent
        palette = load(folder/'paints.json.gz')
        if palette['version'] >= PALETTE_VERSION:
            continue
        if added:
            waiting[parent] = entry
        else:  # a car of GT2 in GT4's body keeps as many colours as it has in GT2
            save(folder, without_the_double(palette['colors']))
    if not waiting:
        return
    print('== Adding the colours of the GT4 cars', flush=True)
    if not tool.is_file():
        raise ValueError(f'{tool.name} is missing')
    profiles = json.loads((ROOT/'scripts/gt4_profiles.json').read_text(encoding='utf-8'))
    reviewed = json.loads((ROOT/'db/gt4-native-interiors.json').read_text(encoding='utf-8'))['cars']
    codes = {e['gt4Model'] for e in waiting.values()}
    files = {}
    with iso.open('rb') as stream:
        disc_index = inventory(stream)
    for item in disc_index['entries']:
        parts = item['path'].split('/')
        if item['kind'] and len(parts) == 3 and parts[0] == 'car' and parts[1] in ('lod', 'open', 'menu'):
            code = parts[2].removesuffix('.pat')
            if code in codes:
                files.setdefault(code, {})[item['path']] = item
    disc = for_toc(profiles, disc_index['toc_fingerprint_sha256'])
    if disc is None:
        raise ValueError('unsupported GT4 disc')
    with tempfile.TemporaryDirectory(prefix='colours-', dir=scratch, ignore_cleanup_errors=True) as work:
        a = argparse.Namespace(pack=pack, iso=iso, files=files, tool=tool, output=Path(work), workers=workers or default_workers(),
                               cabin_sources=reviewed if disc.get('core', True) else {},
                               tool_sha256=hashlib.sha256(tool.read_bytes()).hexdigest())
        jobs = [(p, e, ['open', 'lod'] if p.endswith('-open') else ['lod', 'open']) for p, e in waiting.items()]
        total = kept = 0
        for n, row in enumerate(run_jobs(build, jobs, a), 1):
            total += row['colours']
            if row['reason']:
                kept += 1
                print(f"{row['parent']}: old colours kept, {row['reason']}", flush=True)
            if n % 10 == 0 or n == len(jobs):
                print(f'== Adding the colours of the GT4 cars: {n} of {len(jobs)}', flush=True)
        print(f'Colours: {total} for {len(jobs)} cars, {kept} not changed', flush=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('pack', 'iso', 'tool', 'scratch'):
        p.add_argument('--' + name, type=Path, required=True)
    p.add_argument('--workers', type=int)
    a = p.parse_args()
    repaint(a.pack, a.iso, a.tool.resolve(), a.scratch, a.workers)


if __name__ == '__main__':
    main()
