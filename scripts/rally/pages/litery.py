# litery.py <folder z krojem Archivo (files)> <tools/gt2game>: litery naszych stron (dyno_font.h i polish_letters.h) w kroju "Naklejek rajdowych": Archivo pochyle.
# Szerokosc wierszy zostaje prawie taka sama jak w poprzednim kroju, wiec uklad stron sie nie rozjezdza. Obrazki Leave, Car i Coin zostaja.
import io,re,sys
from pathlib import Path
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from PIL import Image,ImageDraw,ImageFont
F,G=map(Path,sys.argv[1:3]); N=8
SETS={'Small':(88,720,14,18,6),'Medium':(76,860,19,27,8),'Large':(88,900,27,40,12)} # szerokosc, grubosc, wysokosc wersalika, linia pisma, wiersze ponad dla polskich liter
def fonts(wd,wg,cap):
    out=[]
    for sub in('latin','latin-ext'):
        f=instancer.instantiateVariableFont(TTFont(F/f'archivo-{sub}-standard-italic.woff2'),{'wdth':wd,'wght':wg}); f.flavor=None; cm=set(f.getBestCmap()); b=io.BytesIO(); f.save(b); b.seek(0)
        out.append((ImageFont.truetype(b,round(cap/.686*N)),cm))
    return out
def write(path,name,height,base,ff):
    t=path.read_text(); m=re.search(rf'(constexpr Glyph k{name}Glyphs\[\] = \{{)(.*?)(\}};)',t,re.S); codes=[int(x) for x in re.findall(r'\{(\d+),\d+,\d+,\d+(?:,-?\d+)?\}',m[2])]; rows=[]; cov=[]
    for c in codes:
        f=next((f for f,cm in ff if c in cm),ff[0][0]); adv=round(f.getlength(chr(c))/N); digit=48<=c<=57
        if digit: adv=round(max(f.getlength(str(d)) for d in range(10))/N)
        if c==32: adv+=2 # miedzy pochylymi slowami musi byc wiecej miejsca
        x0,y0,x1,y1=f.getbbox(chr(c),anchor='ls'); left=0 if digit else max(0,(-x0+N-1)//N); w=min(255,max(adv,(x1+N-1)//N)+2+left); im=Image.new('L',(w*N,height*N)); shift=(adv*N-f.getlength(chr(c)))/2 if digit else 0
        ImageDraw.Draw(im).text((N+shift+left*N,base*N),chr(c),font=f,fill=255,anchor='ls'); im=im.resize((w,height),Image.BOX); rows.append((c,w,adv,len(cov),-left)); cov+=list(im.getdata())
    line=lambda v,k:'\n'.join(','.join(v[i:i+k])+',' for i in range(0,len(v),k))
    t=t[:m.start()]+m[1]+'\n'+line([f'{{{a},{b},{c},{d},{e}}}' for a,b,c,d,e in rows],8)+'\n'+m[3]+t[m.end():]
    m=re.search(rf'(constexpr uint8_t k{name}Coverage\[\] = \{{)(.*?)(\}};)',t,re.S); t=t[:m.start()]+m[1]+'\n'+line([str(x) for x in cov],40)+'\n'+m[3]+t[m.end():]; path.write_text(t)
for n,(wd,wg,cap,base,up) in SETS.items():
    ff=fonts(wd,wg,cap); t=(G/'dyno_font.h').read_text(); h=int(re.search(rf'Font k{n} = \{{(\d+)',t)[1]); write(G/'dyno_font.h',n,h,base,ff); write(G/'polish_letters.h',n+'Polish',h+up,base+up,ff)
p=G/'dyno_font.h'; t=p.read_text(); i=t.index('// Glyph coverage'); j=t.index('#include'); p.write_text(t[:i]+"// Glyph coverage of our pages' lettering, in the rally-sticker style: Archivo italic, heavy, SIL Open Font License 1.1\n// (third_party/archivo-OFL.txt). Written by a script; do not edit.\n"+t[j:])
