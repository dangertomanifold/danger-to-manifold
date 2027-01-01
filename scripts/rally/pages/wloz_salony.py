# wloz_salony.py <pictures of salony.py> <source tree>: the pieces as PNGs into disc_pages.inc (its list of the pages stays as it is), the
# scanner's sign into scan_sign.h and garage_signs_pl.h
import io,json,re,struct,sys
from pathlib import Path
import imagequant
from PIL import Image
O,F=Path(sys.argv[1]),Path(sys.argv[2])/'src/gt2formats'; names=json.loads((O/'names.json').read_text()); blob=b''; rows=[]; seen={}
def png(a,colours):
    f=io.BytesIO(); imagequant.quantize_pil_image(a,dithering_level=0,max_colors=colours).save(f,'PNG',optimize=True); return f.getvalue()
for n in names:
    if n.endswith('scan'): continue
    a=Image.open(O/f'{n}.png').convert('RGBA'); b=a.getbbox(); d=png(a.crop(b),32 if 'story' in n else 96)
    if d not in seen: seen[d]=len(blob); blob+=d
    rows.append((n,b[0],b[1],seen[d],len(d)))
inc=F/'disc_pages.inc'; s=inc.read_text(); old={m[1] for m in re.finditer(r'^\{"([^"]+)",',s,re.M)}; assert old<=set(r[0] for r in rows)
pad=blob+b'\0'*(-len(blob)%8); w=[f'0x{v:X}' for v in struct.unpack(f'<{len(pad)//8}Q',pad)]
i,j,k=s.index('constexpr Piece kPieces'),s.index('constexpr uint64_t kPng'),s.index('constexpr const char* kList')
s=s[:i]+'constexpr Piece kPieces[] = {\n'+''.join(f'{{"{n}",{x},{y},{a},{l}}},\n' for n,x,y,a,l in rows)+'};\nconstexpr uint64_t kPng[] = {\n'+'\n'.join(','.join(w[i:i+8])+',' for i in range(0,len(w),8))+'\n};\n'+s[k:]
inc.write_text(s)
for n,f,c in(('scan','scan_sign.h','kPng'),('pl-scan','garage_signs_pl.h','kScan')):
    a=Image.open(O/f'{n}.png').convert('RGBA').crop((600,500,886,564)); d=png(a,128); t=(F/f).read_text()
    t,q=re.subn(rf'(\b{c}\[\] = \{{)[^}}]*\}}',lambda m:m[1]+','.join(map(str,d))+'}',t); assert q==1; (F/f).write_text(t)
print(len(rows),'pieces',len(blob),'bytes')
