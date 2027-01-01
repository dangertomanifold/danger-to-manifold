"""Export GT4 course MDLS packets to glTF; keeps vertex colour and model partitions."""
import json, struct, math, hashlib
from array import array
from pathlib import Path
import numpy as np
import gt4_mdls as mdls
import gt4_tex1 as tex
import gt4_course_source as crs



def conservative_visibility(visibility, meshes, access):
    if not visibility:return visibility
    # Large landscape models cross visibility cells. Retain them for wide VR
    # views and mirrors, and retain models never named by any source list.
    span=min(1/(visibility['nx']*visibility['scale'][0]),1/(visibility['nz']*visibility['scale'][1]))
    bounds={}
    for mesh in meshes:
        for primitive in mesh['primitives']:
            extra=primitive.get('extras',{})
            if extra.get('gt4CourseSlot')!=1:continue
            index=extra['gt4CourseModel'];a=access[primitive['attributes']['POSITION']]
            if index not in bounds:bounds[index]=[list(a['min']),list(a['max'])]
            else:
                for k in range(3):bounds[index][0][k]=min(bounds[index][0][k],a['min'][k]);bounds[index][1][k]=max(bounds[index][1][k],a['max'][k])
    if visibility.get('expandedCells',0)<2:
        nx,nz=visibility['nx'],visibility['nz'];original=visibility['cells'];expanded=[];radius=2-visibility.get('expandedCells',0)
        for z in range(nz):
            for x in range(nx):
                neighbors=[original[zz*nx+xx] for zz in range(max(0,z-radius),min(nz,z+radius+1)) for xx in range(max(0,x-radius),min(nx,x+radius+1))]
                expanded.append(sorted(set().union(*map(set,neighbors))) if all(neighbors) else [])
        visibility['cells']=expanded;visibility['expandedCells']=2
    referenced=set().union(*map(set,visibility['cells']))
    retained=set(range(visibility['models']))-referenced
    retained.update(index for index,(lo,hi) in bounds.items() if max(hi[0]-lo[0],hi[2]-lo[2])>=span)
    visibility['cells']=[sorted(set(cell)|retained) if cell else [] for cell in visibility['cells']]
    visibility['retainedLandscapeModels']=sorted(retained)
    return visibility

class _FaceGrid:
    """Faces by their 2D bounds, in cells about as big as each face: finds the few that may overlap another one."""
    def __init__(self,faces,axes):
        self.faces,self.axes,self.levels=faces,axes,{}
        for i,face in enumerate(faces):
            low,high,size=self.bounds(face[1])
            level=max(math.frexp(size)[1],-10);cells=self.levels.setdefault(level,{})
            for cell in self.cells(low,high,level):cells.setdefault(cell,[]).append(i)
    def bounds(self,points):
        low=[min(p[k] for p in points) for k in self.axes];high=[max(p[k] for p in points) for k in self.axes]
        # A little wider than the exact test that follows, which works with rounded differences.
        low=[v-1e-6 for v in low];high=[v+1e-6 for v in high]
        return low,high,max(high[0]-low[0],high[1]-low[1])
    def cells(self,low,high,level):
        x0,y0,x1,y1=(math.floor(math.ldexp(v,-level)) for v in (*low,*high))
        return [(x,y) for x in range(x0,x1+1) for y in range(y0,y1+1)]
    def near(self,points):
        low,high,size=self.bounds(points);found=set()
        for level,cells in self.levels.items():
            if (math.ldexp(size,-level)+2)**2>len(cells):  # a big face over small ones
                x0,y0,x1,y1=(math.floor(math.ldexp(v,-level)) for v in (*low,*high))
                for (x,y),ids in cells.items():
                    if x0<=x<=x1 and y0<=y<=y1:found.update(ids)
            else:
                for cell in self.cells(low,high,level):found.update(cells.get(cell,()))
        return [self.faces[i] for i in sorted(found)]


def _close_pairs(faces,others,axes):
    """For each face the other-side faces that may lie on it, in the authored order. Rough and quick, with a margin:
    the exact tests decide."""
    def arrays(group):
        points=np.array([f[1] for f in group]);flat=points[:,:,axes]
        return points,np.array([f[2] for f in group]),flat.min(1)-1e-6,flat.max(1)+1e-6
    p,n,low,high=arrays(faces);op,on,olow,ohigh=arrays(others);result=[()]*len(faces);step=max(1,1000000//len(others))
    for first in range(0,len(faces),step):
        part=slice(first,first+step)
        i,j=np.nonzero((low[part,None,0]<=ohigh[None,:,0])&(olow[None,:,0]<=high[part,None,0])&(low[part,None,1]<=ohigh[None,:,1])&(olow[None,:,1]<=high[part,None,1]))
        i+=first;keep=(n[i]*on[j]).sum(1)<=-.9999;i,j=i[keep],j[keep]
        keep=np.abs((n[i]*(op[j,0]-p[i,0])).sum(1))<=1e-6;i,j=i[keep],j[keep]
        if len(i):
            starts=np.flatnonzero(np.r_[True,i[1:]!=i[:-1]]);j=j.tolist()
            for a,b,at in zip(starts.tolist(),[*starts[1:].tolist(),len(j)],i[starts].tolist()):result[at]=[others[k] for k in j[a:b]]
    return result


def _covered_opposite_faces(rows):
    # Authored quads can use opposite diagonals for their front and back.
    # Subtract coplanar opposite-facing triangles; cull only fully covered faces.
    faces=[]
    for offset in range(0,len(rows),3):
        points=[tuple(r[:3]) for r in rows[offset:offset+3]]
        u=[points[1][k]-points[0][k] for k in range(3)]
        v=[points[2][k]-points[0][k] for k in range(3)]
        n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
        length=math.sqrt(sum(x*x for x in n))
        if length<1e-12:continue
        faces.append((offset,points,[x/length for x in n]))
    def area(poly):
        return abs(sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(poly,poly[1:]+poly[:1])))*.5 if len(poly)>=3 else 0
    def subtract(poly,clip):
        signed=sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(clip,clip[1:]+clip[:1]))
        sign=1 if signed>0 else -1;outside=[];inside=poly
        for a,b in zip(clip,clip[1:]+clip[:1]):
            if not inside:break
            def distance(p):return sign*((b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]))
            kept=[];removed=[]
            for p,q in zip(inside,inside[1:]+inside[:1]):
                dp,dq=distance(p),distance(q)
                (kept if dp>=0 else removed).append(p)
                if (dp>=0)!=(dq>=0):
                    t=dp/(dp-dq);cross=(p[0]+t*(q[0]-p[0]),p[1]+t*(q[1]-p[1]))
                    kept.append(cross);removed.append(cross)
            if area(removed)>1e-12:outside.append(removed)
            inside=kept
        return outside
    directions={}
    for face in faces:
        normal=face[2];axis=max(range(3),key=lambda k:abs(normal[k]))
        directions.setdefault((axis,normal[axis]>0),[]).append(face)
    close={};covered=set()
    for key,group in directions.items():
        others=directions.get((key[0],not key[1]))
        if not others:continue
        axes=[k for k in range(3) if k!=key[0]]
        if len(group)*len(others)<=30000000:pairs=_close_pairs(group,others,axes)
        else:
            grid=_FaceGrid(others,axes);pairs=[grid.near(face[1]) for face in group]
        for face,found in zip(group,pairs):
            if found:close[face[0]]=found
    for offset,points,normal in faces:
        if offset not in close:continue
        axis=max(range(3),key=lambda k:abs(normal[k]))
        axes=[k for k in range(3) if k!=axis]
        project=lambda p:(p[axes[0]]-points[0][axes[0]],p[axes[1]]-points[0][axes[1]])
        polygon=list(map(project,points));total=area(polygon);remaining=[polygon]
        # Only faces whose bounds touch; in the authored order, so the result is the same as with all of them.
        for other,op,on in close[offset]:
            if other==offset or sum(a*b for a,b in zip(normal,on))>-.999999:continue
            if any(abs(sum(normal[k]*(p[k]-points[0][k]) for k in range(3)))>1e-9 for p in op):continue
            clip=list(map(project,op))
            if any(max(p[k] for p in clip)<min(p[k] for p in polygon) or min(p[k] for p in clip)>max(p[k] for p in polygon) for k in range(2)):continue
            remaining=[part for poly in remaining for part in subtract(poly,clip)]
            if sum(map(area,remaining))<=max(1e-12,total*1e-8):covered.add(offset);break
    return covered


def split_paired_course_faces(groups, materials, paired_materials):
    """Preserve authored front/back colours without drawing both coplanar sides.

    Only fully covered coplanar opposite faces inside the same model/material qualify.
    Unpaired faces and all blend/failure/glare passes retain their original culling.
    """
    for material_id, rows in list(groups.items()):
        material = materials[material_id]
        state = material.get('extras', {}).get('gt2pc', {}).get('coursePass', {})
        if (not material.get('doubleSided', False) or state.get('kind') != 'main'
                or state.get('blend') or state.get('failure')):
            continue
        faces = {}
        for offset in range(0, len(rows), 3):
            points = tuple(tuple(row[:3]) for row in rows[offset:offset+3])
            if len(set(points)) != 3:
                continue
            key = tuple(sorted(points))
            order = tuple(key.index(point) for point in points)
            parity = sum(order[i] > order[j] for i in range(3) for j in range(i+1, 3)) % 2
            faces.setdefault(key, [[], []])[parity].append(offset)
        paired = {offset for sides in faces.values() if all(sides) for side in sides for offset in side}
        paired.update(_covered_opposite_faces(rows))
        if not paired:
            continue
        if material_id not in paired_materials:
            import copy
            replacement = copy.deepcopy(material)
            replacement['doubleSided'] = False
            replacement['name'] = material.get('name', '') + '_authored_sides'
            paired_materials[material_id] = len(materials)
            materials.append(replacement)
        groups[material_id] = [row for offset in range(0, len(rows), 3) if offset not in paired for row in rows[offset:offset+3]]
        groups[paired_materials[material_id]] = [row for offset in range(0, len(rows), 3) if offset in paired for row in rows[offset:offset+3]]


def export(raw, out):
    out=Path(out);out.parent.mkdir(parents=True,exist_ok=True)
    pack=crs.parse_pack(raw);blob=bytearray(); views=[];access=[];images=[];textures=[];materials=[];primitives=[];digests={}
    def buf(values,components):
        while len(blob)%4:blob.append(0)
        start=len(blob);blob.extend(values.astype('<f4').tobytes())
        vi=len(views);views.append(dict(buffer=0,byteOffset=start,byteLength=len(blob)-start))
        ai=len(access);a=dict(bufferView=vi,componentType=5126,count=len(values),type={1:'SCALAR',2:'VEC2',3:'VEC3',4:'VEC4'}[components])
        if components==3:
            columns=values.T.tolist();a.update(min=[min(c) for c in columns],max=[max(c) for c in columns])
        access.append(a);return ai
    env=pack['by_slot'].get(32)
    gain=1.0; light=(0,1,0); ambient=(1,1,1); diffuse=(0,0,0)
    if env and env['magic']==b'Env0':
        base=env['offset']
        gain=min(255,math.floor(struct.unpack_from('<f',raw,base+0x38)[0]*128))/128
        light=struct.unpack_from('<3f',raw,base+0xad0)
        length=math.sqrt(sum(x*x for x in light));light=tuple(x/length for x in light) if length else (0,1,0)
        ambient=struct.unpack_from('<3f',raw,base+0xae0)
        diffuse=struct.unpack_from('<3f',raw,base+0xaf0)
    fog=(0,0,0);fog_start=0;fog_amount=255
    if env and env['magic']==b'Env0':
        fog_scale=struct.unpack_from('<f',raw,base+0x3c)[0]*struct.unpack_from('<f',raw,base+0x38)[0]
        fog=tuple(math.floor(max(0,min(1,x/fog_scale))*255)/255 for x in struct.unpack_from('<3f',raw,base+0x60))
        fog_start=struct.unpack_from('<f',raw,base+0x70)[0]
        fog_amount=math.floor(struct.unpack_from('<f',raw,base+0x74)[0]*255)
    specular=struct.unpack_from('<3f',raw,base+0xb00) if env else (0,0,0)
    glare_color=tuple(x*struct.unpack_from('<f',raw,base+0xc1c)[0] for x in struct.unpack_from('<3f',raw,base+0xc10)) if env else (0,0,0)
    glare_fog=tuple(math.floor(max(0,min(1,x/fog_scale))*255)/255 for x in struct.unpack_from('<3f',raw,base+0xc40)) if env else (0,0,0)
    glare_start=struct.unpack_from('<f',raw,base+0xc50)[0] if env else 0
    glare_amount=math.floor(struct.unpack_from('<f',raw,base+0xc54)[0]*255) if env else 255
    glare_setup=struct.unpack_from('<3I',raw,base+0xc24) if env else (64,64,0)
    if any(v<1 or v>256 for v in glare_setup[:2]) or glare_setup[2]>8:raise ValueError('Unsupported glare target/blur bounds')
    lighting=dict(displayGain=gain,direction=light,ambient=ambient,diffuse=diffuse,specular=specular)
    print('Course lighting:',lighting,flush=True)
    report=[];meshes=[];nodes=[];samplers=[]
    for slot in (1,17,22,21,9,13,50):
        section=pack['by_slot'].get(slot)
        if not section or section['magic']!=b'MDLS':continue
        first_primitive=len(primitives)
        ms=mdls.ModelSet(raw,section['offset']);gs={};mats={};uv_scales={};triangles=0
        def material(key,state):
            identity=(key,state)
            if identity in mats:return mats[identity]
            m=dict(name=f'slot{slot}_{key}',doubleSided=True,alphaMode='MASK',alphaCutoff=0.5,pbrMetallicRoughness=dict(metallicFactor=0,roughnessFactor=1))
            if key is not None:
                si,ti=key;ts=ms.texsets[0][si]
                if ts is not None and ti<len(ts.textures):
                    if si not in gs:gs[si]=ts.build_gs()
                    t0=ts.variant_tex0(ti,0)
                    w,h,px=tex.decode_texture(gs[si],t0)
                    c=tex.clamp_fields(ts.textures[ti]['clamp'])
                    cw=min(w,c['maxu']+1) if c['wms']==2 else w
                    ch=min(h,c['maxv']+1) if c['wmt']==2 else h
                    uv_scales[key]=(w/cw,h/ch)
                    tcc=tex.tex0_fields(t0)['tcc']
                    part=np.frombuffer(px,dtype=np.uint32).reshape(h,w)[:ch,:cw]
                    px=array('I',((part&0xffffff)|((np.minimum(255,(part>>24)*2) if tcc else np.uint32(255))<<24)).astype(np.uint32).tobytes())
                    w,h=cw,ch
                    if not tcc:m['alphaMode']='OPAQUE'
                    sampler=len(samplers)
                    samplers.append(dict(wrapS=33071 if c['wms'] in (1,2) else 10497,wrapT=33071 if c['wmt'] in (1,2) else 10497,magFilter=9729,minFilter=9729))
                    fn=f'{out.stem}_s{slot}_t{si}_{ti}.png';png=tex.png_bytes(w,h,px,scale_alpha=False);(out.parent/fn).write_bytes(png);digests[fn]=hashlib.sha256(png).digest()
                    image=len(images);images.append(dict(uri=fn));textures.append(dict(source=image,sampler=sampler))
                    m['pbrMetallicRoughness']['baseColorTexture']={'index':len(textures)-1}
            mode,af,ref,hasfog,failure,power,equation,rgb_only,cull=state
            m["doubleSided"]=not cull
            m['alphaMode']='BLEND' if mode else 'OPAQUE'
            m['extras']={'gt2pc':{'coursePass':dict(blend=bool(mode),failure=failure,glareColor=list(glare_color),glareSetup=list(glare_setup),kind='glareSource' if slot in (9,50) else 'glareMask' if slot==13 else 'main',specPower=power,blendEquation=equation,rgbOnly=rgb_only,lightDirection=list(light),specular=list(specular),alphaFunc=af,alphaRef=ref,fog=[*glare_fog,glare_start] if hasfog and slot in (9,50) else [*fog,fog_start] if hasfog else [0,0,0,0],fogAmount=glare_amount if slot in (9,50) else fog_amount,gain=1 if slot in (9,50) else gain)}}
            mats[identity]=len(materials);materials.append(m);return mats[identity]
        paired_materials={}
        for mi in range(len(ms.models)):
            groups={};bound=None
            for d in mdls.draw_list(ms,mi):
                # PS2 destination-alpha/shadow passes must not become opaque duplicate surfaces.
                if d['color_mask']==0xffffffff:continue
                if d['color_mask']==0x00ffffff and slot!=13:continue
                equation=(d['blend'] or (0x44,0))[0]
                if equation not in (0x44,0x58,0x48):raise ValueError('Unsupported course blend equation '+str(equation))
                sh=ms.shapes[d['shape']]
                for pk in sh.packets:
                    if pk.tex==0x1ff:bound=None
                    elif pk.tex and d['texset'] is not None:bound=(d['texset'],pk.tex-1)
                    prim=(pk.gif[1]>>15)&0x7ff
                    if pk.tex==0x1ff and prim&0x40:continue
                    key=bound if prim&0x10 else None
                    vs=mdls.packet_vertices(pk,sh.scale)
                    if any(v['pos'] is None for v in vs):continue
                    if d.get('matrix'):
                        m=d['matrix']
                        for v in vs:
                            if v['pos'] is not None:v['pos']=[sum(v['pos'][k]*m[k*4+j] for k in range(3))+m[12+j] for j in range(3)]
                            if v['nrm'] is not None:v['nrm']=[sum(v['nrm'][k]*m[k*4+j] for k in range(3)) for j in range(3)]
                    if not all(-1e6<=x<=1e6 for v in vs for x in v['pos']):raise ValueError(f'Invalid course position slot {slot} model {mi} shape {d["shape"]}')
                    af,ref=d['alpha_func'] or (6,32)
                    hasfog=bool(prim&0x20) and slot!=21
                    if not d['depth_mask'] and d['alpha_fail']==3:af=-1
                    power=(16 if pk.mat>0 and pk.mat<=len(ms.materials) and ms.materials[pk.mat-1][16]>=12 else 8) if sh.vertex_type==4 else 0
                    state=(not d['depth_mask'],af if d['alpha_test'] else -1,ref,hasfog,False,power,equation if prim&0x40 else 0,d['color_mask']==0xff000000,d['cull'] is True)
                    rows=groups.setdefault(material(key,state),[])
                    failure_rows=groups.setdefault(material(key,(True,af,ref,hasfog,True,power,equation if prim&0x40 else 0,True,d['cull'] is True)),[]) if d['depth_mask'] and d['alpha_test'] and d['alpha_fail']==3 else None
                    corners=[]
                    for v in vs:
                        col=v['col'];normal=v['nrm']
                        rgb=[c/128 for c in col[:3]] if col else [1,1,1]
                        if normal and sh.vertex_type!=4:
                            length=math.sqrt(sum(x*x for x in normal))
                            lambert=max(0,sum(normal[k]*light[k] for k in range(3))/length) if length else 0
                            rgb=[min(255/128,(ambient[k]+diffuse[k]*lambert)*(255/128 if key is None else 1)) for k in range(3)]
                        scale=(1 if slot in (9,50) else gain)*(128/255 if key is None else 1)
                        uv=v['uv'] or (0,0);us=uv_scales.get(key,(1,1))
                        row=(*v['pos'],uv[0]*us[0],uv[1]*us[1],*(c*scale for c in rgb),127/128 if power else col[3]/128 if col else 1,*(normal or (0,1,0)))
                        corners.append(row)
                    triangles_here=mdls.strip_triangles(pk.strips);triangles+=len(triangles_here)
                    strip=[corners[i] for tri in triangles_here for i in tri]
                    rows.extend(strip)
                    if failure_rows is not None:failure_rows.extend(strip)
            split_paired_course_faces(groups, materials, paired_materials)
            for mat,rows in groups.items():
                if not rows:continue
                values=np.array(rows,dtype=float)
                pos=buf(values[:,:3],3);uv=buf(values[:,3:5],2);color=buf(values[:,5:9],4);normal=buf(values[:,9:12],3)
                primitives.append(dict(attributes=dict(POSITION=pos,TEXCOORD_0=uv,COLOR_0=color,NORMAL=normal),material=mat,mode=4,extras=dict(gt4CourseSlot=slot,gt4CourseModel=mi)))
        if len(primitives)>first_primitive:
            nodes.append(dict(mesh=len(meshes),name='GT4Sky' if slot in (21,50) else 'GT4Slot'+str(slot)))
            meshes.append(dict(primitives=primitives[first_primitive:]))
        report.append(dict(slot=slot,models=len(ms.models),triangles=sum(access[p['attributes']['POSITION']]['count']//3 for p in primitives[first_primitive:])))
        print(report[-1],flush=True)
    visibility=None
    grids=[]
    for slot in (2,3,4,7,8):
        sec=pack['by_slot'].get(slot)
        if sec and sec['magic']==b'Vls0':grids.append(crs.parse_vls0(raw,sec['offset'],sec['size']))
    if grids:
        g=grids[0]
        signature=lambda v:(v['nx'],v['nz'],v['origin'],v['inv'])
        if all(signature(v)==signature(g) for v in grids):
            cells=[]
            for cell in range(g['nx']*g['nz']):
                ids=set();unrestricted=False
                for v in grids:
                    viewpoints=v['cells'][cell]
                    if not viewpoints:unrestricted=True;break
                    for i in viewpoints:ids.update(v['viewpoints'][i][1])
                cells.append([] if unrestricted else sorted(ids))
            models=len(mdls.ModelSet(raw,pack['by_slot'][1]['offset']).models)
            visibility=dict(nx=g['nx'],nz=g['nz'],origin=g['origin'],scale=g['inv'],models=models,cells=cells)
    unique=[];lookup={};remap={}
    for i,img in enumerate(images):
        digest=digests[img['uri']]
        if digest not in lookup:lookup[digest]=len(unique);unique.append(img)
        remap[i]=lookup[digest]
    for t in textures:t['source']=remap[t['source']]
    images=unique
    (out.with_suffix('.bin')).write_bytes(blob)
    out.write_text(json.dumps(dict(asset=dict(version='2.0',generator='GT2 GT4 course importer'),buffers=[dict(uri=out.with_suffix('.bin').name,byteLength=len(blob))],bufferViews=views,accessors=access,images=images,textures=textures,materials=materials,samplers=samplers,extras=dict(gt4CourseLighting=lighting,gt4CourseVisibility=conservative_visibility(visibility,meshes,access)),meshes=meshes,nodes=nodes,scenes=[dict(nodes=list(range(len(nodes))))],scene=0),allow_nan=False))
    return report

if __name__=='__main__':
    import sys
    export(Path(sys.argv[1]).read_bytes(),Path(sys.argv[2]))
