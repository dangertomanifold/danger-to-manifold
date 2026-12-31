# Puts the picture and the places of make_map.py into the game's source: <its out folder with map.png of 2560 x 1440> <src/gt2formats>
import io,json,struct,sys
from pathlib import Path
from PIL import Image
O,DST=map(Path,sys.argv[1:3]); a=Image.open(O/'map.png').convert('RGB'); assert a.size==(2560,1440)
q=a.quantize(256,method=Image.Quantize.MEDIANCUT,kmeans=2,dither=Image.Dither.NONE); q.convert('RGB').save(O/'packed.png')
P=json.loads((O/'places.json').read_text())
key={'north':('0','0x869'),'west':('0','0xD39'),'east':('0','0x407'),'south':('0','0xB39'),'home':('0','0x398'),'test':('0','0x3A1'),'body':('0xAE','0x3B9'),'license':('0xB0','0x39F'),'race':('0xAF','0x33F'),'exit':('0x0B','0'),
 'garage':('0','0x1FFFF'),'tuning':('0','0x1FFFE'),'circuits':('0','0x1FFFD'),'used':('0','0x1FFFC')}
ours={'workshop':('0','0x1FFE8'),'dyno':('0','0x1FFDB'),'wheel':('0xAE','0x1FFDA'),'save':('0','0x1FFD9'),'load':('0','0x1FFD8'),'menu':('0','0x1FFD5')}
assert set(P)==set(key)|set(ours)
f=io.BytesIO(); q.save(f,'PNG',optimize=True); d=f.getvalue(); n=len(d); d+=b'\0'*(-n%8); w=struct.unpack(f'<{len(d)//8}Q',d); print(n,'bytes')
h=DST/'city_map.h'; t=h.read_text(); i=t.index('kPlaces[] = {\n')+14; j=t.index('};\n',i)
h.write_text(t[:i]+''.join(f'    {{{k}, {g}, {o}, {", ".join(map(str,P[m]))}}}, // {m}\n' for o,x in(('false',key),('true',ours)) for m,(k,g) in x.items())+t[j:])
(DST/'city_map_picture.inc').write_text('// A PNG file as little-endian 64-bit words, written by embed_map.py.\nconstexpr size_t kMapBytes = %d;\nconstexpr uint64_t kMapPng[] = {\n%s\n};\n'%(n,'\n'.join(','.join(f'0x{x:X}' for x in w[i:i+10])+',' for i in range(0,len(w),10))))
