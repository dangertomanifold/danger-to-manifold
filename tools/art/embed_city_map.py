# Packs the two pictures of make_city_map.py into the game's source: <out folder of make_city_map.py> <src/gt2formats>
import io,json,struct,sys
from pathlib import Path
from PIL import Image, ImageChops
O,DST=map(Path,sys.argv[1:3])
a=Image.open(O/'map.png').convert('RGB'); b=Image.open(O/'map-wash.png').convert('RGB'); box=ImageChops.difference(a,b).getbbox()
# one palette; the signs and the logo count more than the streets
s=Image.new('RGB',(2560,2400)); s.paste(a); logo=a.crop((350,1290,690,1400))
for i in range(35): s.paste(logo,(i%7*340,1440+i//7*110))
for i in range(4): s.paste(a.crop((1170,520,1390,750)),(i*220,2000)); s.paste(a.crop((2000,1250,2210,1380)),(1000+i*210,2000)); s.paste(a.crop((1980,120,2120,280)),(i*140,2230)); s.paste(a.crop((770,540,940,720)),(700+i*170,2230))
pal=s.quantize(256,method=Image.Quantize.MEDIANCUT,kmeans=2); q=lambda i:i.quantize(palette=pal,dither=Image.Dither.FLOYDSTEINBERG)
q(a).convert('RGB').save(O/'packed.png')
P=json.loads((O/'places.json').read_text())
key={'north':('0','0x869'),'west':('0','0xD39'),'east':('0','0x407'),'south':('0','0xB39'),'home':('0','0x398'),'test':('0','0x3A1'),'body':('0xAE','0x3B9'),'license':('0xB0','0x39F'),'race':('0xAF','0x33F'),'dyno':('0xAD','0x32A'),'exit':('0x0B','0'),
 'garage':('0','0x1FFFF'),'tuning':('0','0x1FFFE'),'circuits':('0','0x1FFFD'),'used':('0','0x1FFFC')}
def words(im):
    f=io.BytesIO(); im.save(f,'PNG',optimize=True); d=f.getvalue(); n=len(d); d+=b'\0'*(-n%8); w=struct.unpack(f'<{len(d)//8}Q',d)
    return n,'\n'.join(','.join(f'0x{x:X}' for x in w[i:i+10])+',' for i in range(0,len(w),10))
n0,w0=words(q(a)); n1,w1=words(q(b.crop(box))); print(n0,n1,box)
h=DST/'city_map.h'; t=h.read_text(); i=t.index('kPlaces[] = {\n')+14; j=t.index('};\n',i)
h.write_text(t[:i]+''.join(f'    {{{t_}, {g}, {", ".join(map(str,P[k]))}}}, // {k}\n' for k,(t_,g) in key.items())+t[j:])
(DST/'city_map_picture.inc').write_text(f'''// PNG files as little-endian 64-bit words, written by embed_city_map.py.
constexpr size_t kMapBytes = {n0}, kWashBytes = {n1};
constexpr int kWashX = {box[0]}, kWashY = {box[1]};
constexpr uint64_t kMapPng[] = {{\n{w0}\n}};
constexpr uint64_t kWashPng[] = {{\n{w1}\n}};
''')
