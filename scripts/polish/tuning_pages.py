# The Polish words of the tuning pages, set in the same drawing: pl.py <signs folder> <latin woff2> <latin-ext woff2>  -> <n>.svg in <signs folder>/pl
import base64,re,sys
from pathlib import Path
O,L,X=map(Path,sys.argv[1:]); (O/'pl').mkdir(exist_ok=True); b=lambda p:base64.b64encode(p.read_bytes()).decode()
W={'SHOP':'SKLEP','TUNE UP':'TUNING','PARTS LINEUP':'CZĘŚCI','SERVICE':'SERWIS','DAYS':'DZIEŃ','INTAKE':'DOLOT','EXHAUST':'WYDECH','BRAKES':'HAMULCE','ENGINE':'SILNIK','DRIVETRAIN':'NAPĘD','SUSPENSION':'ZAWIESZENIE','TIRES':'OPONY','ELECTRONICS':'ELEKTRONIKA','OTHERS':'INNE',
'HEADERS &amp; EXHAUST':'KOLEKTORY I WYDECH','FORGED INTERNALS':'KUTY DÓŁ','PORT &amp; POLISH':'PORTING GŁOWICY','FUEL':'PALIWO','TIMING KIT':'ROZRZĄD','NA TUNE-UP':'WOLNOSSĄCE','DISPLACEMENT':'POJEMNOŚĆ','IGNITION':'ZAPŁON','WATER PUMP':'POMPA WODY'}
for i in (0,1,3):
    s=(O/f'{i}.svg').read_text(); s=re.sub(r'@font-face\{[^}]*\}',lambda m:f'@font-face{{font-family:L;src:url(data:font/woff2;base64,{b(L)})}}@font-face{{font-family:L;src:url(data:font/woff2;base64,{b(X)});unicode-range:U+0100-02FF}}',s,count=1)
    s=re.sub(r'>([^<>]+)</text>',lambda m:'>'+W.get(m[1],m[1])+'</text>',s); (O/'pl'/f'{i}.svg').write_text(s)
