"""Export authored Pat0 colours as an additive overlay for an immutable GT4 pack.

Uses the native gt4tool Tex1 decoder. Alpha masks, meshes and UVs stay
byte-identical. Only RGB texels actually changed by a validated paint patch are
replaced. Original data and every decoder output remain under work.
"""
import argparse, hashlib, json, re, struct, subprocess, threading
from pathlib import Path
import numpy as np
from PIL import Image
from gt4_jobs import row_path, run_jobs

# CarInfoRecord::PaintCount is five bits: colours above this are never selected.
MAX_PAINTS = 32

def u32(data, at): return struct.unpack_from('<I', data, at)[0]
def sha(data): return hashlib.sha256(data).hexdigest()
def decode_paints(a, parent, raw, data, body, size, pat, colors, sets, images):
    """Yield {image: RGBA} for the unpainted body and then every paint, None for a paint that does not fit.

    One start of the tool decodes all of them and sends them through a pipe."""
    temp = None
    source = raw
    if len(data) != raw.stat().st_size:  # the paints come from a separate .pat file
        temp = a.output/'_decode'/(row_path(a.output,parent).stem+'.car'); temp.parent.mkdir(parents=True,exist_ok=True)
        temp.write_bytes(data); source = temp
    if not images:
        yield from ({} for _ in range(-1,colors)); return
    wanted = ','.join(f'{setid}.{index}@{sets[setid]}' for setid,index,_ in images.values())
    process = subprocess.Popen([str(a.tool),'paints',str(source.resolve()),'--body',str(body),'--size',str(size),
        '--pat',str(pat),'--colors',str(colors),'--images',wanted],stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    watch = threading.Timer(600,process.kill); watch.start()
    def take(count):
        block = process.stdout.read(count)
        if len(block) != count: raise ValueError(f'Paint decoder stopped at {parent}: '+process.stderr.read().decode('utf-8','replace'))
        return block
    try:
        for _ in range(-1,colors):
            if not take(1)[0]:
                yield None; continue
            result = {}
            for key in images:
                w,h = struct.unpack('<II',take(8))
                result[key] = np.frombuffer(take(w*h*4),dtype=np.uint8).reshape(h,w,4)
            yield result
        if take(4) != b'DONE' or process.wait(): raise ValueError('Paint decoder failed: '+parent)
    finally:
        watch.cancel(); process.kill(); process.stdout.close(); process.stderr.close(); process.wait()
        if temp: temp.unlink(missing_ok=True)

def build(job, a):
    parent, entry, ids, dump = job
    raw = dump.with_name(dump.name.removesuffix('_dump')) if dump else None
    if raw is None or not raw.is_file():
        directory = 'open' if parent.endswith('-open') else 'lod'
        raw = a.vol/'car'/directory/entry['gt4Model']
    data = raw.read_bytes()
    if data[:4] != b'CAR4': raise ValueError('Missing CAR4: '+str(raw))
    body, pat = u32(data,24), u32(data,28)
    external = raw.with_suffix('.pat')
    if not external.is_file(): external = a.vol/'car'/raw.parent.name/(raw.name+'.pat')
    if not pat and external.is_file():
        pat = len(data); data += external.read_bytes()
    colors = struct.unpack_from('<H', data, pat+16)[0] if pat else 0
    size = u32(data,body+16)
    table = u32(data,body+0x44); lst = u32(data,body+table)
    sets = [body+u32(data,body+lst+4*i) for i in range(struct.unpack_from('<H',data,body+0x1c)[0])]
    images = {}
    for field in ['mesh','cockpitMesh']:
        mesh = a.pack/entry[field]; doc = json.loads(mesh.read_text())
        for im in doc.get('images',[]):
            key = im['uri']; match = re.fullmatch(r'textures/(\d+)\.(\d+)\.png',key)
            if not match: raise ValueError('Unrecognized image: '+key)
            images[key] = (int(match[1]),int(match[2]),np.array(Image.open(mesh.parent/key).convert('RGBA')))
    dest = a.output/parent; dest.mkdir(parents=True,exist_ok=True)
    baseline = {}
    decoder = decode_paints(a, parent, raw, data, body, size, pat, min(colors,MAX_PAINTS), sets, images)
    for c in range(-1, min(colors, MAX_PAINTS)):
        decoded = next(decoder)
        if decoded is None:
            print(f'Warning: {parent} paint {c} outside model bounds, using base paint',flush=True)
            continue
        for key,(_,_,original) in images.items():
            # The importer keeps the used top-left CLAMP rectangle.
            z = decoded[key][:original.shape[0],:original.shape[1]]
            if z.shape != original.shape: raise ValueError('Image dimensions changed')
            decoded[key] = z
        if c < 0:
            baseline = decoded
            for key,(_,_,original) in images.items():
                if not np.array_equal(original[:,:,:3],baseline[key][:,:,:3]):
                    raise ValueError('Decoder RGB differs from original: '+parent+'/'+key)
            palettes = [{'sourceColor':-1,'images':{}}]; seen = {()}; changes = []
            continue
        signature = []; sample = []
        for key,(_,_,original) in images.items():
            changed = np.any(decoded[key][:,:,:3]!=baseline[key][:,:,:3],axis=2)
            if not np.any(changed): continue
            rgba = original.copy();rgba[changed,:3] = decoded[key][changed,:3]
            # Only the signature is consumed by build_gt4_native; the native
            # pass writes the shipped images. A full PNG here was an unused
            # duplicate and could fill the drive on multi-colour cars.
            signature.append((key,sha(rgba.tobytes())))
            sample.extend(rgba[changed,:3][::max(1,np.count_nonzero(changed)//64)].tolist())
            changes.extend(original[changed,:3][::max(1,np.count_nonzero(changed)//64)].tolist())
        signature = tuple(sorted(signature))
        if signature in seen: continue
        seen.add(signature)
        rgb = np.median(sample,axis=0).astype(int) if sample else np.array([128]*3)
        palettes.append({'sourceColor':c,'chip':int(rgb[0])|int(rgb[1])<<8|int(rgb[2])<<16,'images':{}})
    if not colors: palettes = [{'sourceColor':-1,'images':{}}];changes=[]
    rgb = np.median(changes,axis=0).astype(int) if changes else np.array([128]*3)
    palettes[0]['chip'] = int(rgb[0])|int(rgb[1])<<8|int(rgb[2])<<16
    result = {'format':'gt4-paints','version':1,'colors':palettes}
    (dest/'colors.json').write_text(json.dumps(result,separators=(',',':'))+'\n')
    for _ in decoder: pass  # checks that the decoder finished properly
    return {'parent':parent,'ids':ids,'colors':len(palettes),'patchColors':colors,'rawSha256':sha(raw.read_bytes()),
        'source':str(raw),'textureTexels':sum(x[2].shape[0]*x[2].shape[1] for x in images.values())}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for field in ['pack','output','vol','tool']:p.add_argument('--'+field,type=Path,required=True)
    p.add_argument('--cars',nargs='+');p.add_argument('--workers',type=int,default=4);a=p.parse_args()
    a.output = a.output.resolve();a.tool=a.tool.resolve();a.pack=a.pack.resolve();a.vol=a.vol.resolve()
    if not a.output.is_relative_to(Path('work').resolve()):p.error('Output must be under work')
    manifest=json.loads((a.pack/'manifest.json').read_text());provenance=json.loads((a.pack/'provenance.json').read_text())
    dumps={Path(j['mesh']).parent.as_posix():Path(j['dump']) for j in provenance['models']}
    jobs={}
    for id,e in manifest['cars'].items():
        if a.cars and id not in a.cars:continue
        parent=Path(e['mesh']).parent.as_posix();jobs.setdefault(parent,[parent,e,[],dumps.get(parent)])[2].append(id)
    a.output.mkdir(parents=True,exist_ok=True);report=[];index={'format':'gt4-paint-overlay','version':1,'cars':{}}
    for r in run_jobs(build,jobs.values(),a):
        report.append(r)
        for id in r['ids']:index['cars'][id]=r['parent']+'/colors.json'
        if len(report)%20==0:print('Paints',len(report),'/',len(jobs),flush=True)
    (a.output/'manifest.json').write_text(json.dumps(index,indent=2)+'\n')
    (a.output/'report.json').write_text(json.dumps({'sourceManifestSha256':sha((a.pack/'manifest.json').read_bytes()),'models':report},indent=2)+'\n')
    print('Ready',len(index['cars']),'cars,',len(report),'meshes',flush=True)
if __name__=='__main__':main()
