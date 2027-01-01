"""Preserve the owned GT4 car's complete colour draw program, not OBJ heuristics.

Generated assets and source extracts stay under work. The baseline pack and
the GT4 parser checkout are read-only inputs.
"""
import argparse, gzip, hashlib, json, os, re, struct
from pathlib import Path
from PIL import Image
from gt4_jobs import run_jobs, run_tool
import numpy as np
from gt4_native_instances import resolve_draws
from gt4_native_cabins import merge_cabin,split_exterior_glazing

# CarInfoRecord::PaintCount is five bits, so the GT2 UI can only select 32.
# Extra GT4 colours are unreachable data and multiply the pack by their count.
MAX_PAINTS=32
# 2: without the unpainted body, and with every colour of an added GT4 car (repaint_gt4.py brings older sets up to date)
PALETTE_VERSION=2
DEFAULT_MATERIAL=[1,1,1,1]*2+[0,0,0,1]*2+[0]

def car_paint_counts(directories):
    counts={}
    for directory in directories:
        for path in Path(directory).glob('*.json'):
            try: doc=json.loads(path.read_text(encoding='utf-8-sig'))
            except (OSError,ValueError): continue
            car=doc.get('carId',path.stem)
            counts[car]=max(counts.get(car,1),len(doc.get('paints',[])))
    return counts

def model_paint_limit(ids, manifest, counts):
    if not counts:return MAX_PAINTS
    # GT2's list says one colour for an added GT4 car, but the game takes the
    # colours of these cars from their own palette: all of them are wanted.
    def count(car):return MAX_PAINTS if manifest.get(car,{}).get('required') else counts.get(car,MAX_PAINTS)
    return max(1,min(MAX_PAINTS,max(count(car) for car in ids)))

def paint_colours(base):
    """The colours of a texture, one place of each and which one every pixel has: worked out once for all the paints."""
    return np.unique(np.ascontiguousarray(base).view('<u4').reshape(-1),return_index=True,return_inverse=True)

def paint_delta(base, target, colours=None):
    b=np.asarray(base,dtype=np.uint8);t=np.asarray(target,dtype=np.uint8)
    if b.shape!=t.shape or b.ndim!=3 or b.shape[2]!=4:raise ValueError('Paint image dimensions differ from its base')
    if colours is not None:
        # Nearly always a paint is the same picture with another palette. The
        # result is the one that the general way below comes to.
        old,first,which=colours;t32=np.ascontiguousarray(t).view('<u4').reshape(-1);new=t32[first]
        if np.array_equal(new[which.reshape(-1)],t32):
            pairs=np.stack((old,new),axis=1)[old!=new]
            if not len(pairs):return None
            payload=struct.pack('<4sII',b'GT4P',1,0)+struct.pack('<I',len(pairs))+pairs.astype('<u4').tobytes()
            if len(payload)<1024:
                packed=gzip.compress(payload,compresslevel=6,mtime=0)
                return packed if len(packed)<len(payload) else payload
    changed=np.any(b!=t,axis=2)
    if not changed.any():return None
    b32=np.ascontiguousarray(b).view('<u4').reshape(-1);t32=np.ascontiguousarray(t).view('<u4').reshape(-1)
    flat=changed.reshape(-1);idx=np.flatnonzero(flat);old=b32[idx];new=t32[idx]
    def smaller(payload):
        packed=gzip.compress(payload,compresslevel=6,mtime=0)
        return packed if len(packed)<len(payload) else payload
    # A palette remap is tiny; only valid when each old colour has one new
    # colour and no unchanged pixel would be caught by the mapping.
    both=np.unique(old.astype(np.uint64)<<np.uint64(32)|new);payload=None
    pairs=np.stack((both>>np.uint64(32),both&np.uint64(0xffffffff)),axis=1).astype(np.uint32)
    if len(np.unique(pairs[:,0]))==len(pairs) and not np.isin(b32[~flat],pairs[:,0]).any():
        pairs=pairs[np.argsort(pairs[:,0],kind='stable')]
        payload=struct.pack('<4sII',b'GT4P',1,0)+struct.pack('<I',len(pairs))+pairs.astype('<u4').tobytes()
        if len(payload)<1024:return smaller(payload)
    ys,xs=np.nonzero(changed);x0,x1=int(xs.min()),int(xs.max())+1;y0,y1=int(ys.min()),int(ys.max())+1
    bbox=struct.pack('<4sII',b'GT4P',1,1)+struct.pack('<IIII',x0,y0,x1-x0,y1-y0)+np.ascontiguousarray(t[y0:y1,x0:x1]).tobytes()
    pixels=struct.pack('<4sII',b'GT4P',1,2)+struct.pack('<I',len(idx))+np.column_stack((idx.astype('<u4'),new.astype('<u4'))).tobytes()
    other=smaller(bbox if len(bbox)<=len(pixels) else pixels)
    remap=smaller(payload) if payload else None
    return other if remap is None or len(other)<len(remap) else remap

def write_bytes(p,data):
    p.parent.mkdir(parents=True,exist_ok=True)
    if p.is_file() and p.read_bytes()==data:return
    temporary=p.with_name(p.name+'.tmp');temporary.write_bytes(data);temporary.replace(p)

def write(p,v):
    data=(json.dumps(v,separators=(',',':'))+'\n').encode('utf8')
    write_bytes(p,gzip.compress(data,compresslevel=6,mtime=0) if p.suffix=='.gz' else data)

def visible_material(values,kind):
    # Native VU type 1 reads RGB ambient/diffuse/specular/emission. Its power
    # has no visible effect without specular; material alpha is not vertex alpha.
    if kind==1:return values[0:3]+values[4:7]+values[8:11]+values[12:15]+[values[16] if any(values[8:11]) else 0]
    if kind==4:return values[8:11]+[values[16] if any(values[8:11]) else 0]
    # Types 0/2/5 use packet vertex colours rather than Pat0 material fields.
    return []

def decode_pixels(file,address,tcc):
    # The colours of a car are all in one file, "paints.rgba@<where>".
    name,_,at=file.name.partition('@')
    with file.with_name(name).open('rb') as f:
        f.seek(int(at or 0));w,h=struct.unpack("<II",f.read(8));im=np.frombuffer(f.read(w*h*4),dtype=np.uint8).reshape(h,w,4).copy()
    im[:,:,3]=np.minimum(im[:,:,3].astype(np.uint16)*2,255).astype(np.uint8) if tcc else 255
    u,v,loU,hiU,loV,hiV=address
    xs=np.arange(w);ys=np.arange(h)
    if u==2:xs=np.clip(xs,loU,hiU)
    elif u==3:xs=(xs&loU)|hiU
    if v==2:ys=np.clip(ys,loV,hiV)
    elif v==3:ys=(ys&loV)|hiV
    if xs.max()>=w or ys.max()>=h:raise ValueError("GS address exceeds allocated texture")
    if np.array_equal(xs,np.arange(w)) and np.array_equal(ys,np.arange(h)):return im
    return im[ys[:,None],xs[None,:]]

def decode_texture(file,address,tcc):
    return Image.fromarray(decode_pixels(file,address,tcc),"RGBA")

def body_colour(draws,images):
    """The colour that covers most of the body, for a car whose paints do not change a texture."""
    area={}
    for d,_ in draws:
        if d['type']!=1 or d['texture']<0 or d['wheel']>=0 or d['blend'] or d.get('interiorOnly'):continue
        im=images[d['texset'],d['texture']];h,w=im.shape[:2]
        v=np.asarray(d['vertices'],dtype=np.float64);v=v[:len(v)//3*3].reshape(-1,3,v.shape[1])
        size=np.linalg.norm(np.cross(v[:,1,:3]-v[:,0,:3],v[:,2,:3]-v[:,0,:3]),axis=1);uv=v[:,:,6:8].mean(axis=1)
        x=np.floor(uv[:,0]*w).astype(np.int64)%w;y=np.floor(uv[:,1]*h).astype(np.int64)%h
        for rgba,a in zip(im[y,x].tolist(),size.tolist()):
            if rgba[3]>127 and max(rgba[:3])>4: # pure black is the underside and the shell inside
                total=area.setdefault(tuple(c>>5 for c in rgba[:3]),[0,0,0,0]);total[0]+=a
                for k in range(3):total[k+1]+=a*rgba[k]
    best=max(area.values(),default=None,key=lambda t:t[0])
    return [round(c/best[0]) for c in best[1:]] if best and best[0] else [128]*3

def build_palette(parent,meta,native,dest,limit,draws,addressing,base_images,base_hashes):
    """Write the deltas of every colour of the car and return the rows of paints.json.gz.

    The file's own body is not a colour of GT4: paint 0 is the same car with its finished materials. Offering both gave
    the game a second sample, of an unrelated colour, that changed nothing."""
    sources=[d['material'] for d,_ in draws];kinds=[d['type'] for d,_ in draws];mats=meta['materials'][0]
    count=min(limit,len(meta['paintMaterials']))
    rows=[];seen=set();different={};known={};written=set();directory=dest/'paints'
    for colour in range(count) if count else [-1]:
        material_set=mats if colour<0 else meta['paintMaterials'][colour]
        values=[material_set[m] if 0<=m<len(material_set) else DEFAULT_MATERIAL for m in sources]
        images={};pictures={}
        if colour>=0 and meta['paintImages']:
            for name,file in meta['paintImages'][colour].items():
                tkey=tuple(map(int,name.split('.')))
                if tkey not in addressing:continue
                address,tcc=addressing[tkey]
                image=decode_pixels(native/file,address,tcc)
                if tkey not in known:known[tkey]=paint_colours(base_images[tkey])
                delta=paint_delta(base_images[tkey],image,known[tkey])
                if delta is None:continue
                # A delta is only valid against the base it was built from:
                # remaps and pixel indices can mean something else elsewhere.
                digest=hashlib.sha256(base_hashes[tkey].encode('ascii')+delta).hexdigest()
                target=directory/(digest+'.delta.gz')
                if digest not in written:
                    # Written in place: paints.json.gz comes last, and without it every one of them is checked again.
                    if not written:directory.mkdir(parents=True,exist_ok=True)
                    written.add(digest)
                    if not target.is_file() or target.read_bytes()!=delta:target.write_bytes(delta)
                images['textures/'+name+'.png']=parent+'/paints/'+target.name
                pictures[tkey]=image
        signature=json.dumps([images,[visible_material(v,k) for v,k in zip(values,kinds)]],sort_keys=True,separators=(',',':'))
        if signature in seen:continue
        seen.add(signature)
        for tkey,image in pictures.items():
            pixels,plain=(np.ascontiguousarray(i).view('<u4')[:,:,0]&0xffffff for i in (image,base_images[tkey]))
            changed=pixels!=plain
            if changed.any():different[tkey]=different.get(tkey,False)|changed
        rows.append(({'sourceColor':colour,'images':images,'materials':values},pictures))
    # The sample of a colour: its texels in the places that differ between the colours, the same places for each of them.
    places={}
    for tkey,mask in different.items():
        flat=np.flatnonzero(mask);places[tkey]=flat[::max(1,len(flat)//64)]
    parts=[i for i in range(len(sources)) if len({tuple(r['materials'][i][4:7]) for r,_ in rows})>1]
    plain=None if places or parts else body_colour(draws,base_images)
    palette=[]
    for row,pictures in rows:
        if places:
            texels=[pictures.get(k,base_images[k])[:,:,:3].reshape(-1,3)[at] for k,at in places.items()]
            c=np.median(np.concatenate(texels),axis=0).astype(int).tolist()
        elif parts:
            c=[round(255*max(0,min(1,v))) for v in max((row['materials'][i][4:7] for i in parts),key=lambda q:max(q)-min(q))]
        else:c=plain
        palette.append({'sourceColor':row['sourceColor'],'images':row['images'],'chip':c[0]|c[1]<<8|c[2]<<16,'materials':row['materials']})
    return palette

def read_draws(a,parent,e,raw,limit):
    """Everything the tool knows about a car: its data, the folder with its textures and its draws with their lamp states."""
    # The metadata tool writes one raw RGBA per paint colour; stop it at the
    # colours this model's GT2 cars can actually show.
    env=dict(os.environ,GT4_MAX_PAINTS=str(limit))
    cabin=getattr(a,'cabin_sources',{}).get(e.get('gt4Model',''))
    if cabin:
        if cabin['directory'] not in ('open','lod','menu'):raise ValueError('Invalid cabin source directory')
        raw=a.vol/'car'/cabin['directory']/e['gt4Model']
        if not raw.is_file():raise ValueError('Missing reviewed cabin source '+str(raw))
        if hashlib.sha256(raw.read_bytes()).hexdigest()!=cabin['sourceSha256']:raise ValueError('Reviewed cabin source changed')
    elif not raw.is_file():
        raw=a.vol/'car'/raw.parent.name/raw.name
    native=a.output/'decode'/parent
    native.mkdir(parents=True,exist_ok=True)
    external=raw.with_suffix('.pat')
    if not external.is_file():external=a.vol/'car'/raw.parent.name/(raw.name+'.pat')
    cached=native/'draws.json'
    inputs={'tool':a.tool_sha256,'source':hashlib.sha256(raw.read_bytes()).hexdigest(),
            'pat':hashlib.sha256(external.read_bytes()).hexdigest() if external.is_file() else None,
            'paintLimit':limit}
    stamp=native/'inputs.json'
    try:previous_inputs=json.loads(stamp.read_text())
    except (OSError,ValueError):previous_inputs=None
    try:version=json.loads(cached.read_text()).get('version')
    except (OSError,ValueError):version=0
    if version!=8 or previous_inputs!=inputs:
        r=run_tool([str(a.tool),str(raw),str(native),str(external)],text=True,env=env)
        if r.returncode:raise RuntimeError(parent+': '+r.stderr)
        write(stamp,inputs)

    meta=json.loads((native/'draws.json').read_text())
    fallback=None
    # Some locked special cars have a placeholder race body (only frame/lights).
    # Use their complete authored menu body when it has substantially more real
    # geometry; retain the same source units/alignment and original draw states.
    race_triangles=sum(len(d['vertices'])//3 for state in meta['states'] for d in state)
    menu=a.vol/'car'/'menu'/raw.name
    if raw.parent.name=='lod' and race_triangles<1200 and menu.is_file():
        menu_native=a.output/'decode'/(parent+'-menu')
        menu_native.mkdir(parents=True,exist_ok=True)
        menu_cache=menu_native/'draws.json'
        try:menu_version=json.loads(menu_cache.read_text()).get('version')
        except (OSError,ValueError):menu_version=0
        if menu_version!=8:
            r=run_tool([str(a.tool),str(menu),str(menu_native)],text=True,env=env)
            if r.returncode:raise RuntimeError(parent+': '+r.stderr)
        menu_meta=json.loads(menu_cache.read_text())
        menu_triangles=sum(len(d['vertices'])//3 for state in menu_meta['states'] for d in state)
        if menu_triangles>race_triangles*2:
            fallback={'reason':'placeholder race body','raceTriangles':race_triangles,'menuTriangles':menu_triangles}
            raw=menu;native=menu_native;meta=menu_meta
    if cabin and cabin.get('donor'):
        donor=cabin['donor'];donor_raw=a.vol/'car'/donor['directory']/e['gt4Model']
        if hashlib.sha256(donor_raw.read_bytes()).hexdigest()!=donor['sourceSha256']:raise ValueError('Cabin donor source changed')
        donor_native=a.output/'decode'/(parent+'-cabin');donor_native.mkdir(parents=True,exist_ok=True)
        # Only the cabin's materials and textures are merged; its paints are unused.
        r=run_tool([str(a.tool),str(donor_raw),str(donor_native)],text=True,
            env=dict(os.environ,GT4_MAX_PAINTS='1'))
        if r.returncode:raise RuntimeError(parent+': '+r.stderr)
        donor_meta=json.loads((donor_native/'draws.json').read_text())
        def copy_texture(old,new):write_bytes(native/f'{new[0]}.{new[1]}.rgba',(donor_native/f'{old[0]}.{old[1]}.rgba').read_bytes())
        meta=merge_cabin(meta,donor_meta,donor,copy_texture)
    all_draws=resolve_draws(meta['states'])
    if cabin and cabin.get('glazingPackets'):
        all_draws=split_exterior_glazing(all_draws,cabin['glazingPackets'])
    return raw,native,meta,[(d,mask) for d,mask in all_draws if d['vertices']],fallback,cabin

def build(job,a):
    parent,e,ids,dump,limit=job
    raw,native,meta,all_draws,fallback,cabin=read_draws(a,parent,e,dump.with_name(dump.name.removesuffix('_dump')),limit)
    dest=a.output/'native-v16'/parent;dest.mkdir(parents=True,exist_ok=True)
    # The old OBJ export's packed-position unit differs from the native parser.
    # Reuse the cross-checked scale/offset derived from the complete body.
    previous=json.loads(a.alignment.read_text());align=next(r for r in previous if r['parent']==parent)
    sc=align['nativeScale'];offset=align['nativeOffset']
    old=json.loads((a.pack/e['mesh']).read_text())
    old_cockpit=json.loads((a.pack/e['cockpitMesh']).read_text())
    rear=set()
    stats=json.loads((a.pack/parent/'conversion.json').read_text())
    for p,s in ([] if cabin else zip(old_cockpit['meshes'][0]['primitives'],stats['cockpit']['shapes'])):
        if old_cockpit['materials'][p['material']].get('extras',{}).get('gt2pc',{}).get('rearView'):
            rear.add(int(re.match(r'shape(\d+)',s['shape'])[1]))
    gltf={'asset':{'version':'2.0','generator':'owned GT4 native CAR4 draw importer'},'scene':0,
        'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0}],'meshes':[{'primitives':[]}],
        'materials':[],'images':[],'textures':[],'samplers':[{'wrapS':33071,'wrapT':33071}],
        'buffers':[],'bufferViews':[],'accessors':[]}
    binary=bytearray();textures={};base_images={};base_hashes={};material_sources=[];addressing={}
    def acc(v,width):
        at=len(binary)
        for row in v:binary.extend(struct.pack('<'+'f'*width,*row))
        view=len(gltf['bufferViews']);gltf['bufferViews'].append({'buffer':0,'byteOffset':at,'byteLength':len(binary)-at})
        i=len(gltf['accessors']);gltf['accessors'].append({'bufferView':view,'componentType':5126,'count':len(v),'type':'VEC'+str(width)})
        return i
    # Full callback masks retain on/off material substitutions, not just shapes
    # absent in the off state. Original environment geometry remains independent.
    reflection_vertices=glass=triangles=0
    mats=meta['materials'][0]
    for d,mask in all_draws:
        v=d['vertices']
        pbr={'baseColorFactor':[1,1,1,1],'metallicFactor':0,'roughnessFactor':1}
        if d['texture']>=0:
            tkey=d['texset'],d['texture']
            if tkey not in textures:
                address=d['address'];tcc=d['textureAlpha'];addressing[tkey]=(address,tcc)
                im=decode_texture(native/f'{tkey[0]}.{tkey[1]}.rgba',address,tcc);base_images[tkey]=np.asarray(im)
                base_hashes[tkey]=hashlib.sha256(np.ascontiguousarray(base_images[tkey]).tobytes()).hexdigest()
                name=f'textures/{tkey[0]}.{tkey[1]}.png';(dest/'textures').mkdir(exist_ok=True)
                base=a.pack/parent/name
                original=Image.open(base).convert('RGBA') if base.is_file() else None
                if original and original.size==im.size and original.tobytes()==im.tobytes():uri='../../'+parent+'/'+name
                else:
                    target=dest/name
                    existing=Image.open(target).convert('RGBA') if target.is_file() else None
                    if existing is None or existing.size!=im.size or existing.tobytes()!=im.tobytes():
                        temporary=target.with_name(target.name+'.tmp');im.save(temporary,format='PNG');temporary.replace(target)
                    uri=name
                textures[tkey]=len(gltf['images']);gltf['images'].append({'uri':uri,'extras':{'paintKey':name}})
                sampler=len(gltf['samplers']);gltf['samplers'].append({'wrapS':10497 if address[0] in (0,3) else 33071,'wrapT':10497 if address[1] in (0,3) else 33071})
                gltf['textures'].append({'source':textures[tkey],'sampler':sampler})
            pbr['baseColorTexture']={'index':textures[tkey]}
        m=d['material'];values=mats[m] if 0<=m<len(mats) else DEFAULT_MATERIAL
        native_mat={'type':d['type'],'values':values,'alphaFunc':d['alphaFunc'],'alphaRef':d['alphaRef'],
            'textureFunction':d.get('textureFunction',0),'textureAlpha':d.get('textureAlpha',0),'alphaFail':d['alphaFail'],'cull':d['cull'],'blendEquation':d['blendEquation'],'depthWrite':d['depthWrite']}
        env=d['type'] in (2,4);blend=d['blend'] and d['blendEquation']==0x44
        if d['blend'] and d['blendEquation'] not in (0x44,0x58,0x48):
            raise ValueError(f'Unsupported native blend {parent}: {d["blendEquation"]:x}')
        mi=len(gltf['materials']);material_sources.append(m)
        gltf['materials'].append({'name':f'native-{d["shape"]}-{d["packet"]}',
            'alphaMode':'BLEND' if blend else 'MASK','doubleSided':not d['cull'],'pbrMetallicRoughness':pbr,
            'extras':{'gt2pc':{'nativeGt4':native_mat,'reflection':env,'rearView':d['shape'] in rear,
                'interiorOnly':d.get('interiorOnly',False),'exteriorOnly':d.get('exteriorOnly',False),
                'cockpitControl':bool(cabin and [d['shape'],d['packet']] in cabin.get('controls',[])),
                'lampStates':0 if mask==63 else mask,'wheelAttachment':d['wheel'],
                'wheelSpinning':d['spinning']}}})
        gltf['meshes'][0]['primitives'].append({'attributes':{
            'POSITION':acc([[q[k]*sc+(offset[k] if d['wheel']<0 else 0) for k in range(3)] for q in v],3),
            'NORMAL':acc([q[3:6] for q in v],3),'TEXCOORD_0':acc([q[6:8] for q in v],2),
            'COLOR_0':acc([q[8:12] for q in v],4)},'material':mi,'mode':4})
        if env:reflection_vertices+=len(v)
        if blend:glass+=1
        triangles+=len(v)//3
    gltf['buffers']=[{'uri':'body.bin.gz','byteLength':len(binary)}]
    write_bytes(dest/'body.bin.gz',gzip.compress(binary,compresslevel=6,mtime=0));write(dest/'body.gltf.gz',gltf)
    palettes=build_palette(parent,meta,native,dest,limit,all_draws,addressing,base_images,base_hashes)
    write(dest/'paints.json.gz',{'format':'gt4-native-paints','version':PALETTE_VERSION,'colors':palettes})
    return {'parent':parent,'ids':ids,'triangles':triangles,'reflectionVertices':reflection_vertices,'glassPrimitives':glass,
        'materials':len(material_sources),'paints':len(palettes),'rawSha256':hashlib.sha256(raw.read_bytes()).hexdigest(),
        'source':str(raw),'nativeScale':sc,'nativeOffset':offset,'sourceFallback':fallback,'cabinSource':cabin}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('pack','output','tool','alignment','vol'):p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--paints',type=Path,help='Not used any more')
    p.add_argument('--cars',nargs='+');p.add_argument('--workers',type=int,default=4)
    p.add_argument('--gt2-catalog',nargs='+',type=Path,default=[],help='export-cars directories whose paint lists limit each model')
    p.add_argument('--cabin-sources',type=Path,default=Path(__file__).resolve().parents[1]/'db/gt4-native-interiors.json',help='Hash-bound reviewed source decisions keyed by GT4 code')
    p.add_argument('--skip-reviewed-cabins',action='store_true',help='Disc revision whose open-car sources are not hash-bound to the reviewed retail decisions')
    a=p.parse_args()
    a.cabin_sources=json.loads(a.cabin_sources.read_text())['cars'] if a.cabin_sources and not a.skip_reviewed_cabins else {}
    for name in ('pack','output','tool','alignment','vol'):setattr(a,name,getattr(a,name).resolve())
    a.gt2_catalog=[path.resolve() for path in a.gt2_catalog]
    a.tool_sha256=hashlib.sha256(a.tool.read_bytes()).hexdigest()
    if not a.output.is_relative_to(Path('work').resolve()):p.error('Output must be under work')
    manifest=json.loads((a.pack/'manifest.json').read_text())['cars']
    # Alignment records also bind each model to its original CAR4 input. This
    # supports a release pack whose earlier OBJ intermediate was archived.
    alignment=json.loads(a.alignment.read_text())
    dumps={m['parent']:Path(m['source']+'_dump') for m in alignment};jobs={}
    paint_counts=car_paint_counts(a.gt2_catalog)
    for id,e in manifest.items():
        if a.cars and id not in a.cars:continue
        code=e.get('gt4Model','')
        if (not a.skip_reviewed_cabins and (a.vol/'car/open'/code).is_file() and
                not e.get('nativeInterior') and code not in a.cabin_sources):
            raise ValueError('Authored open source has no reviewed interior decision: '+code)
        if code in a.cabin_sources and not all(k in a.cabin_sources[code] for k in ('eye','mirror','openTop')):
            raise ValueError('Incomplete reviewed cabin profile: '+code)
        parent=Path(e['mesh']).parent.as_posix();jobs.setdefault(parent,[parent,e,[],dumps[parent]])[2].append(id)
    for job in jobs.values():job.append(model_paint_limit(job[2],manifest,paint_counts))
    report=[];index={'format':'gt4-native-overlay','version':1,'cars':{}}
    for r in run_jobs(build,jobs.values(),a):
        report.append(r)
        for id in r['ids']:index['cars'][id]=r['parent']+'/body.gltf.gz'
        if len(report)%20==0:print(f'Native cars {len(report)}/{len(jobs)}',flush=True)
    write(a.output/'native-v16'/'manifest.json',index);write(a.output/'report.json',report)
    cabins={'format':'gt4-native-interiors','version':1,'cars':{}}
    for row in report:
        decision=row['cabinSource']
        if not decision or 'eye' not in decision:continue
        for id in row['ids']:
            cabins['cars'][id]={'mesh':index['cars'][id],'nativeInterior':True,**{k:decision[k] for k in ('openTop','eye','mirror','speedometer') if k in decision}}
    write(a.output/'native-v16'/'interiors.json',cabins)
    print(json.dumps({'cars':len(index['cars']),'models':len(report),'triangles':sum(r['triangles'] for r in report),
        'paints':sum(r['paints'] for r in report)}),flush=True)
if __name__=='__main__':main()
