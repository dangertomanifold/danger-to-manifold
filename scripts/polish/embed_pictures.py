"""embed.py <pictures> <polish pictures> <polish_pictures.inc>: what differs, as small PNGs that replace their place in the picture"""
import sys,io,struct,os,numpy as np,cv2
from PIL import Image
S,P,O=sys.argv[1:]; names=sorted(n[:-4] for n in os.listdir(P) if n.endswith('.png')); out=[]; tab=[]; k=0; total=0
for n in names:
    a=np.array(Image.open(f'{S}/{n}.png').convert('RGBA')).astype(int); b=np.array(Image.open(f'{P}/{n}.png')); d=(abs(a-b).max(2)>(2 if n[:5]!='kMap' and n!='kMapDistricts' else 14)).astype(np.uint8)
    c,_,st,_=cv2.connectedComponentsWithStats(cv2.dilate(d,np.ones((9,25))))
    for x,y,w,h,area in st[1:]:
        ys,xs=np.where(d[y:y+h,x:x+w]); 
        if len(ys)<12: continue
        x0,y0,x1,y1=x+xs.min(),y+ys.min(),x+xs.max()+1,y+ys.max()+1; i=Image.fromarray(b[y0:y1,x0:x1])
        q=i.quantize(128,method=Image.Quantize.FASTOCTREE) if b[y0:y1,x0:x1,3].min()<255 else i.convert('RGB').quantize(128,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.NONE)
        f=io.BytesIO(); q.save(f,'PNG',optimize=True); v=f.getvalue(); total+=len(v); L=len(v); v+=b'\0'*(-L%8); w8=struct.unpack(f'<{len(v)//8}Q',v)
        out.append('constexpr uint64_t kPl%d[] = {%s};'%(k,','.join('0x%X'%z for z in w8))); tab.append('{%sPng, kPl%d, %d, %d, %d}'%(n,k,L,x0,y0)); k+=1
open(O,'w').write('// Polish words for the pictures above, written by scripts/polish/pictures: each PNG replaces its place in the picture.\n'+'\n'.join(out)+'\nstruct PolishPart { const uint64_t* picture; const uint64_t* words; size_t bytes; int x, y; };\nconstexpr PolishPart kPolishParts[] = {\n'+',\n'.join(tab)+'};\n')
print(k,'parts',total,'bytes')
