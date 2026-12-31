# The GT-mode map over the whole screen: our own drawing after the disc's map. Writes an SVG of 1920 x 1080 (16:9; the
# menus' 512 x 480 frame is x 240 .. 1680) and the signs' places in menu pixels.
#   make_city_map.py <label font> <out folder>
import base64, json, math, random, sys
from pathlib import Path
from shapely.geometry import LineString, Polygon, MultiPolygon, Point, box
from shapely.ops import unary_union, polygonize
from shapely import affinity
FONT,OUT=sys.argv[1:3]; R=random.Random(20)
W,H=1920,1080; SCREEN=box(-20,-20,W+20,H+20)
def smooth(pts,n=14):  # Catmull-Rom
    p=[pts[0]]+list(pts)+[pts[-1]]; out=[]
    for i in range(1,len(p)-2):
        a,b,c,d=p[i-1:i+3]
        for k in range(n):
            t=k/n; out.append(tuple(.5*(2*b[j]+(c[j]-a[j])*t+(2*a[j]-5*b[j]+4*c[j]-d[j])*t*t+(3*b[j]-a[j]-3*c[j]+d[j])*t**3) for j in(0,1)))
    return out+[pts[-1]]
def path(g,close=False):
    if g.is_empty: return ''
    if hasattr(g,'geoms'): return ''.join(path(x) for x in g.geoms)
    if g.geom_type=='Polygon': return ''.join('M'+'L'.join(f'{x:.1f} {y:.1f}' for x,y in r.coords[:-1])+'Z' for r in [g.exterior,*g.interiors])
    if g.geom_type=='LineString': return 'M'+'L'.join(f'{x:.1f} {y:.1f}' for x,y in g.coords)
    return ''
# ---- land and water: the river from the north-west to the bay, the bay with its piers in the south
coast=smooth([(-40,1010),(150,985),(330,930),(520,905),(610,925),(700,940),(830,930),(905,860),(1010,838),(1140,842),(1215,850),(1290,842),(1390,835),(1500,818),(1590,770),(1650,700),(1740,640),(1830,560),(1960,520)])
bay=Polygon(coast+[(1980,1120),(-60,1120)])
island=Polygon(smooth([(570,1000),(660,975),(780,985),(890,1000),(940,1030),(850,1052),(700,1048),(600,1040),(570,1000)]))
piers=[LineString([(1330,830),(1345,1010)]).buffer(17,cap_style='flat'),LineString([(1405,825),(1432,985)]).buffer(24,cap_style='flat'),
       LineString([(1010,965),(1190,948)]).buffer(6),LineString([(1600,745),(1705,905)]).buffer(8),LineString([(1745,620),(1850,760)]).buffer(11,cap_style='flat')]
river_c=smooth([(-40,90),(120,110),(250,60),(330,120),(395,250),(450,330),(560,385),(700,365),(840,350),(960,318),(1090,292),(1185,310),(1225,400),(1240,560),(1228,700),(1250,860)])
river2_c=smooth([(1185,310),(1330,285),(1420,215),(1470,130),(1560,60),(1640,-30)])
river=unary_union([LineString(river_c).buffer(21),LineString(river2_c).buffer(15)])
harbour=Polygon(smooth([(1760,-40),(1790,60),(1850,90),(1880,170),(1970,190),(1990,-60)],10))
lake=Polygon(smooth([(-40,300),(40,285),(88,330),(60,390),(-40,410)],10))
dry=unary_union([island,*piers]); sea=unary_union([bay,harbour]).difference(dry); water=unary_union([sea,river,lake]).intersection(SCREEN); land=SCREEN.difference(water)
# ---- the main roads; the quarters between them have a grid of their own
arterials=[[(-40,215),(300,190),(700,150),(1100,80),(1300,30),(1400,-30)],[(-40,560),(300,540),(700,480),(1000,440),(1400,390),(1960,330)],
 [(-40,770),(260,760),(620,690),(960,650),(1300,600),(1600,560),(1960,470)],[(-40,960),(230,910),(480,850),(760,780),(1010,700),(1165,645),(1300,600)],
 [(300,-40),(330,120),(420,400),(470,640),(520,880)],[(720,-40),(735,200),(760,480),(800,770),(830,900)],[(1090,-40),(1120,240),(1150,520),(1175,830)],
 [(1420,-40),(1440,250),(1480,520),(1520,800)],[(1700,-40),(1720,260),(1760,460),(1800,570)],[(40,-40),(90,300),(130,620),(160,970)],
 [(380,-40),(700,90),(930,200),(1120,250)],[(1134,370),(1420,190),(1700,120),(1960,60)],[(470,640),(300,500),(120,330),(-40,230)]]
art=[LineString(smooth(a,8)) for a in arterials]
hw=[LineString(smooth(p)) for p in ([(905,-40),(915,150),(930,280),(985,420),(1010,620),(960,760),(700,850),(420,905),(150,965),(-40,1000)],[(-40,455),(160,430),(330,300),(560,265),(800,262),(925,262),(1080,235),(1260,190),(1420,90),(1500,-40)],
   [(1000,560),(1180,585),(1420,660),(1590,655),(1760,560),(1960,430)])]
ramps=[LineString(smooth(p)) for p in ([(918,190),(870,245),(800,262)],[(925,240),(960,300),(1030,248)],[(935,300),(885,268),(840,262)],[(330,300),(300,360),(350,420),(330,300)],[(1000,520),(1040,570),(1100,572)])]
zones=[z for z in polygonize(unary_union(art+[SCREEN.exterior])) if z.area>900]
minor,middle,blocks=[],[],[]
corridor=unary_union([h.buffer(9) for h in hw])
for z in zones:
    c=z.centroid; angle=-7+R.uniform(-5,5)+(26 if R.random()<.16 else 0); s1=R.choice([34,40,46]); s2=R.choice([52,64,78]); r=math.hypot(z.bounds[2]-z.bounds[0],z.bounds[3]-z.bounds[1])
    lines=[]
    for step,turn in((s1,0),(s2,90)):
        k=-r/2+R.uniform(0,step)
        while k<r/2:
            cuts=[-r/2,r/2] if R.random()<.55 else [-r/2,R.uniform(-r/4,r/4),r/2]
            for a,b in zip(cuts,cuts[1:]):
                if len(cuts)>2 and R.random()<.22: continue
                l=affinity.translate(affinity.rotate(LineString([(a,k),(b,k)]),angle+turn,origin=(0,0)),c.x,c.y); lines.append((l,k))
            k+=step*R.uniform(.82,1.25)
    inside=z.intersection(land.buffer(-7)).difference(corridor)
    if inside.is_empty: continue
    for i,(l,_) in enumerate(lines):
        g=l.intersection(inside)
        for q in getattr(g,'geoms',[g]):
            if q.length>16: (middle if i%4==1 else minor).append(q)
    net=unary_union([l for l,_ in lines]+[inside.boundary])
    for b in polygonize(net):
        b=b.intersection(inside).buffer(-3.2)
        if b.area>140: blocks.append(b)
shades=['#101419','#13181e','#161c23','#1a2028']; parks=['#0f2a20','#123024']
out=[]; add=out.append
label=base64.b64encode(Path(FONT).read_bytes()).decode()
add(f'''<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{W}" height="{H}" viewBox="0 0 {W} {H}"><defs><style>@font-face{{font-family:L;src:url(data:font/woff2;base64,{label})}}text{{font-family:L}}</style>
<linearGradient id="sea" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#3f5f7d"/><stop offset="1" stop-color="#1d3146"/></linearGradient>
<linearGradient id="type" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffffff"/><stop offset=".55" stop-color="#e6e8ea"/><stop offset="1" stop-color="#a9aeb4"/></linearGradient>
<linearGradient id="amber" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffc13d"/><stop offset="1" stop-color="#f29400"/></linearGradient>
<linearGradient id="orange" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ff8426"/><stop offset="1" stop-color="#d85200"/></linearGradient>
<linearGradient id="red" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ee2a2a"/><stop offset="1" stop-color="#b40008"/></linearGradient>
<linearGradient id="white" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffffff"/><stop offset="1" stop-color="#d3d7db"/></linearGradient>
<radialGradient id="vig" cx=".5" cy=".5" r=".72"><stop offset=".55" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity=".62"/></radialGradient>
<filter id="glow" x="-5%" y="-5%" width="110%" height="110%"><feGaussianBlur stdDeviation="5"/></filter><filter id="soft" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="9"/></filter>
<filter id="drop" x="-30%" y="-30%" width="160%" height="170%"><feDropShadow dx="0" dy="5" stdDeviation="5" flood-color="#000" flood-opacity=".75"/></filter></defs>
<rect width="{W}" height="{H}" fill="#07090c"/>''')
for col in shades+parks: add(f'<path fill="{col}" d="'+''.join(path(b) for i,b in enumerate(blocks) if (parks[i%2] if (i*7919)%29==0 else shades[(i*31+i//7)%4])==col)+'"/>')
def roads(lines,colour,width,extra=''): add(f'<path fill="none" stroke="{colour}" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round" {extra} d="'+''.join(path(l) for l in lines)+'"/>')
roads(minor,'#6b4410',1.5); roads(middle,'#a86a12',2)
add(f'<path fill="url(#sea)" d="{path(water)}"/>')
for d,o in((10,.34),(26,.2),(48,.12)): add(f'<path fill="none" stroke="#9cc3e2" stroke-opacity="{o}" stroke-width="1.3" d="{path(sea.buffer(-d))}"/>')
add(f'<path fill="none" stroke="#c98a26" stroke-width="2" stroke-opacity=".8" d="{path(water)}"/>')
crossing=[a.difference(bay.buffer(4)).difference(harbour) for a in art]   # over the river on bridges, never into the bay
roads(crossing,'#ffa51e',7,'opacity=".3" filter="url(#glow)"'); roads(crossing,'#0a0805',7.5); roads(crossing,'#f0a024',3.6)
over=[h.difference(harbour) for h in hw]
roads(ramps,'#07090c',8); roads(over,'#07090c',14); roads(ramps,'#8f969e',3.4); roads(over,'#b9c0c7',8.5); roads(over,'#2a2f35',1.6)
add(f'<rect width="{W}" height="{H}" fill="url(#vig)"/>')
# ---- the signs. Icons are drawn in a box of 100 x 112
K='#0b0b0d'
def car(cx,y,s=1,c=K,hole='#f7a51a'):
    return f'<g transform="translate({cx} {y}) scale({s})"><path fill="{c}" d="M-22 0L-15-17Q-14-20-10-20H10Q14-20 15-17L22 0Q29 2 29 9V19H22V27H12V19H-12V27H-22V19H-29V9Q-29 2-22 0Z"/><path fill="{hole}" d="M-15.500-1L-10.500-14H10.500L15.500-1Z"/><circle cx="-19" cy="9" r="4.500" fill="{hole}"/><circle cx="19" cy="9" r="4.500" fill="{hole}"/></g>'
city='<path fill="%s" d="M16 100V38L22 32V24L30 18L38 24V32L43 36V100ZM47 100V52L53 47H60L65 52V100ZM69 100V66H76V60H84V100Z"/>'%K
gauge=''.join(f'<rect x="48" y="17" width="4" height="{13 if i%3==0 else 8}" fill="#f7a51a" transform="rotate({i*30} 50 56)"/>' for i in range(12))
flag=''.join(f'<rect x="{9+i*16.4:.1f}" y="{9+j*15.700:.1f}" width="16.500" height="15.800" fill="{K}"/>' for i in range(5) for j in range(6) if (i+j)%2==0)
icons={
 'dyno':('amber',f'<path d="M20 14V46H84" fill="none" stroke="{K}" stroke-width="5"/><path d="M26 41C40 39 46 22 60 19S76 20 83 24" fill="none" stroke="{K}" stroke-width="5.500" stroke-linecap="round"/>'+car(50,72,.92)+f'<circle cx="30" cy="99" r="5" fill="{K}"/><circle cx="70" cy="99" r="5" fill="{K}"/><rect x="14" y="103" width="72" height="3.500" fill="{K}"/>'),
 'wash':('amber',''.join(f'<path fill="{K}" d="M{x} 12Q{x+10} 30 {x+10} 38A10 10 0 0 1 {x-10} 38Q{x-10} 30 {x} 12Z"/>' for x in(24,50,76))+car(50,77,1.05)),
 'circuits':('red','<path d="M22 90L18 60L30 44L24 24L42 16L60 24L58 44L70 56L82 50L84 74L68 92Z" fill="none" stroke="#fff" stroke-width="9" stroke-linejoin="round"/><path d="M46 80V102" stroke="#0b0b0d" stroke-width="6"/>'),
 'city':('orange',city),
 'body':('amber',f'<path fill="{K}" d="M46 12H82L76 34H69V42H84Q88 42 88 46V58H84L80 100H62L60 60H42V56L32 53V45L42 42H59V34H52Z"/><path d="M52 60Q46 72 55 82" fill="none" stroke="{K}" stroke-width="5"/>'+''.join(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{K}"/>' for x,y,r in((22,49,3.4),(13,41,3.2),(12,56,3.2),(21,63,3),(20,34,3),(12,71,2.800)))),
 'race':('white',flag),
 'home':('red',f'<path fill="{K}" d="M50 12L92 62H77V101H59V72H41V101H23V62H8Z"/>'),
 'license':('red',f'<path fill="{K}" d="M44 14H56L72 82H28Z"/><path d="M38.500 42H61.500M34.500 60H65.500" stroke="#d01418" stroke-width="7"/><path fill="{K}" d="M16 86H84L90 99H10Z"/>'),
 'garage':('amber',f'<path fill="{K}" d="M50 12L92 40V52H82V102H76V56H24V102H18V52H8V40Z"/><rect x="24" y="62" width="52" height="5" fill="{K}"/>'+car(50,84,.72)),
 'used':('amber',f'<path fill="{K}" d="M33 12H84V46H33L18 29Z"/><circle cx="31" cy="29" r="4.500" fill="#f7a51a"/><text x="60" y="41" font-size="36" text-anchor="middle" fill="#fff">Cr</text>'+car(50,72,1)),
 'test':('amber',f'<circle cx="50" cy="56" r="42" fill="{K}"/>{gauge}<path d="M47 60L69 30L55 63Z" fill="#f7a51a"/><circle cx="50" cy="59" r="7.500" fill="#f7a51a"/>'),
 'tuning':('amber',f'<path fill="{K}" d="M86 24L72 38L62 36L60 26L74 12Q56 6 46 20Q41 29 45 40L16 78Q8 90 18 98Q28 105 37 94L62 55Q76 58 84 47Q91 36 86 24Z"/><circle cx="26" cy="88" r="5.500" fill="#f7a51a"/>')}
signs=[ # name, icon, words, middle of the icon, scale
 ('dyno','dyno','DYNO',372,232,1),('circuits','circuits','CIRCUITS',640,168,1),('north','city','NORTH CITY',925,132,1),('body','body','BODY SHOP',1238,176,1),('east','city','EAST CITY',1540,150,1),
 ('west','city','WEST CITY',350,520,1),('race','race','GO RACE',640,470,1.12),('home','home','HOME',958,478,1.34),('license','license','LICENSE',1268,500,1),('garage','garage','ADRIAN\'S GARAGE',1528,470,1.06),
 ('used','used','USED CARS',430,790,1),('test','test','QUARTER MILE',700,800,1),('tuning','tuning','TUNING',955,806,1.06),('south','city','SOUTH CITY',1240,806,1)]
def sign(name,icon,words,x,y,s):
    base,art_=icons[icon]; size=52*(1+(s-1)*.75); ty=56*s+size*.78+13
    face=f'<rect x="-3" y="-3" width="106" height="118" rx="13" fill="#0a0a0c"/><rect width="100" height="112" rx="10" fill="url(#{base})"/><rect x="2" y="2" width="96" height="108" rx="8.500" fill="none" stroke="#fff" stroke-opacity=".34" stroke-width="2"/>'
    clip=art_
    text=lambda extra:f'<text x="0" y="{ty:.1f}" font-size="{size:.1f}" text-anchor="middle" letter-spacing="1.200" {extra}>{words}</text>'
    return (f'<g transform="translate({x} {y})">'+text('fill="#000" stroke="#000" stroke-width="20" stroke-linejoin="round" opacity=".62" filter="url(#soft)"')+
      f'<g filter="url(#drop)"><g transform="scale({s}) translate(-50 -56)">{face}{clip}</g></g>'+text('fill="#0a0c0f" stroke="#0a0c0f" stroke-width="7" stroke-linejoin="round" transform="translate(0 2)"')+text('fill="url(#type)"')+'</g>')
body=''.join(sign(*s) for s in signs)
ex,ey=1580,985; body+=f'<g transform="translate({ex} {ey})" filter="url(#drop)"><rect x="-75" y="-45" width="150" height="90" rx="13" fill="#0a0a0c"/><rect x="-72" y="-42" width="144" height="84" rx="10" fill="url(#amber)"/><rect x="-66" y="-36" width="132" height="72" rx="6" fill="none" stroke="{K}" stroke-width="3"/><circle cx="-24" cy="-22" r="7" fill="{K}"/><path d="M-50-4L-40-14L-26-12L-16-2L-6-3M-27-11L-34 7L-22 14L-25 28M-34 7L-40 17L-54 17" fill="none" stroke="{K}" stroke-width="7" stroke-linecap="round" stroke-linejoin="round"/><path fill="{K}" d="M4-6H32V-19L58 0L32 19V6H4Z"/></g>'
o=Path(OUT); o.mkdir(exist_ok=True)
(o/'map.svg').write_text(''.join(out)+body+'</svg>')
x,y=[(s[3],s[4]) for s in signs if s[0]=='dyno'][0]
(o/'map-wash.svg').write_text(''.join(out)+body.replace(sign(*signs[0]),sign('wash','wash','CAR WASH',x,y,1))+'</svg>')
place={}
for n,_,_,x,y,s in signs: place[n]=(x-50*s,y-56*s,x+50*s,y+56*s)
place['exit']=(ex-75,ey-45,ex+75,ey+45)
places={n:[round((a-240)/2.8125),round(b/2.25),round((c-240)/2.8125),round(d/2.25)] for n,(a,b,c,d) in place.items()}
(o/'places.json').write_text(json.dumps(places)); print(len(blocks),len(minor),places)
