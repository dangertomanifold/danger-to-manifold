# wloz_strony.py <pictures of strony.py> <source tree>: My Home's and the Tuning Shop's pages into the game's source, the Polish ones as the
# parts that differ (scripts/polish/embed_pictures.py and merge_pictures.py)
import io,re,struct,subprocess,sys,tempfile,shutil
from pathlib import Path
from PIL import Image
O,S=Path(sys.argv[1]),Path(sys.argv[2]); F=S/'src/gt2formats'; total=0
def packed(img):
    global total
    f=io.BytesIO(); img.save(f,'PNG',optimize=True); d=f.getvalue(); n=len(d); total+=n; d+=b'\0'*(-n%8); w=struct.unpack(f'<{len(d)//8}Q',d)
    return n,'\n'.join(','.join(f'0x{x:X}' for x in w[i:i+10])+',' for i in range(0,len(w),10))
def put(name,img):
    f=F/('home_pages.inc' if name.startswith('Home') else 'tuning_pages.inc'); s=f.read_text(); n,w=packed(img)
    s,k=re.subn(rf'(constexpr size_t k{name}Bytes = )\d+(;\s*constexpr uint64_t k{name}Png\[\] = \{{).*?\}};',lambda m:f'{m[1]}{n}{m[2]}\n{w}\n}};',s,flags=re.S); assert k==1,(name,k); f.write_text(s)
names=['HomeHome','HomeGarage','HomeStatus']+[f'Signs{i}' for i in range(9)]
t=Path(tempfile.mkdtemp()); (t/'en').mkdir(),(t/'pl').mkdir()
for n in names:
    for l in('en','pl'):
        a=Image.open(O/f'{n}-{l}.png').convert('RGBA')
        if n[0]=='S': # clear pixels carry no colour
            b=Image.new('RGBA',a.size); b.paste(a,mask=a.getchannel('A').point(lambda v:255 if v else 0)); a=b
        a.save(t/l/f'k{n}.png')
        if l=='en': put(n,a if n[0]=='S' else a.convert('RGB').quantize(256,method=Image.Quantize.MEDIANCUT,kmeans=2,dither=Image.Dither.NONE))
for s,a in(('embed_pictures',[t/'en',t/'pl',t/'pl.inc']),('merge_pictures',[t/'pl.inc',F/'polish_pictures.inc'])): subprocess.run([sys.executable,S/f'scripts/polish/{s}.py',*a],check=True)
if len(sys.argv)>3: shutil.copy(t/'pl.inc',sys.argv[3])
shutil.rmtree(t); print('bytes',total)
