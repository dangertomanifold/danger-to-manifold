# The Tuning Shop's pages in the style of make_town_maps.py: an SVG of 1920 x 1080 each (only the signs, the photograph lies
# under it) and the items' places in menu pixels.   make_tuning_pages.py <label font> <out folder>
import base64,json,sys
from pathlib import Path
FONT,OUT=sys.argv[1:3]; W,H=1920,1080; K='#0b0b0d'; A='#f9a71c'
label=base64.b64encode(Path(FONT).read_bytes()).decode()
rot=lambda n,f,cx=50,cy=50,a=0:''.join(f'<g transform="rotate({a+i*360/n:.1f} {cx} {cy})">{f}</g>' for i in range(n))
brakes=(f'<circle cx="42" cy="50" r="38" fill="{K}"/><circle cx="42" cy="50" r="19.500" fill="none" stroke="{A}" stroke-width="2.600"/><circle cx="42" cy="50" r="8" fill="{A}"/>'+rot(5,f'<circle cx="42" cy="36.500" r="2" fill="{A}"/>',42)
 +rot(9,f'<path d="M42 27Q46 21 52 17" fill="none" stroke="{A}" stroke-width="2.200" stroke-linecap="round"/>',42)
 +f'<path d="M70 12L86 8L91 20Q98 50 91 80L86 92L70 88L66 78Q76 50 66 22Z" fill="{K}" stroke="{A}" stroke-width="3" stroke-linejoin="round"/><path d="M75 24H86Q91 36 91 46H78Q78 34 75 24ZM78 54H91Q91 64 86 76H75Q78 66 78 54Z" fill="{A}"/>')
turbo=(f'<path d="M50 11H94V37H84Q90 60 74 77Q64 89 48 89H6V63H16Q10 40 24 24Q34 12 50 11Z" fill="{K}"/><path d="M87 8V40M13 60V92" stroke="{A}" stroke-width="2.400"/><path d="M89 8H96V40H89ZM4 60H11V92H4Z" fill="{K}"/><circle cx="50" cy="50" r="25" fill="none" stroke="{A}" stroke-width="2.600"/>'
 +rot(9,f'<path d="M50 43Q46 36 52 28.500Q60 30 62 34Q54 36 52.500 43.500Z" fill="{A}"/>')+f'<circle cx="50" cy="50" r="3" fill="{A}"/>'+rot(4,f'<circle cx="50" cy="19" r="2.600" fill="{A}"/>',a=45))
tires=(f'<circle cx="50" cy="50" r="45" fill="{K}"/><circle cx="50" cy="50" r="38.500" fill="none" stroke="{A}" stroke-width="1.800" stroke-dasharray="26 5 9 8.400"/><circle cx="50" cy="50" r="31" fill="{A}"/><circle cx="50" cy="50" r="27.500" fill="{K}"/>'
 +rot(5,f'<path d="M45.500 50L43.500 20H56.500L54.500 50Z" fill="{A}"/>')+f'<circle cx="50" cy="50" r="12.500" fill="{A}"/><circle cx="50" cy="50" r="4.200" fill="{K}"/>'+rot(5,f'<circle cx="50" cy="41.500" r="1.900" fill="{K}"/>',a=36))
def gear(x,y,w,h,n,lean): # a cog from the side
    s=h/n; return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="1.500" fill="{K}"/>'+''.join(f'<path d="M{x+2.200} {y+s*(i+.5)+lean/2:.2f}L{x+w-2.200} {y+s*(i+.5)-lean/2:.2f}" stroke="{A}" stroke-width="{s*.36:.2f}"/>' for i in range(n))
drivetrain=(f'<path d="M4 23H96V33H4ZM4 67H96V77H4Z" fill="{K}"/>'+gear(13,6,13,42,8,0)+gear(13,50,13,44,8,0)+gear(30,12,17,31,6,4)+gear(30,45,17,49,9,-4)+gear(51,6,15,43,8,4)+gear(51,51,15,37,7,-4)+gear(70,14,16,29,6,4)+gear(70,45,16,49,9,-4))

# The four other icons, drawn here as well.
muffler=(f'<rect x="4" y="36" width="60" height="38" rx="15" fill="{K}"/><rect x="60" y="28" width="35" height="28" rx="3" fill="{K}"/><ellipse cx="90" cy="42" rx="6.500" ry="11" fill="{A}"/><path d="M14 45H52M14 55H54M14 65H52" stroke="{A}" stroke-width="3" stroke-linecap="round"/><path d="M24 36V24H36M46 36V24H56" fill="none" stroke="{K}" stroke-width="5"/>')
def piston(x,y): return f'<path d="M{x} {y}H{x+28}V{y+24}H{x}Z" fill="{K}"/><path d="M{x+3} {y+6}H{x+25}M{x+3} {y+12}H{x+25}" stroke="{A}" stroke-width="2.200"/><circle cx="{x+14}" cy="{y+18}" r="3" fill="{A}"/><path d="M{x+11} {y+22}H{x+17}L{x+20} {y+48}H{x+8}Z" fill="{K}"/><circle cx="{x+14}" cy="{y+54}" r="11" fill="{K}"/><circle cx="{x+14}" cy="{y+54}" r="5" fill="{A}"/>'
engine=piston(14,6)+piston(58,24)+f'<path d="M4 88H96V96H4Z" fill="{K}"/>'
suspension=(f'<g transform="rotate(28 50 50)"><rect x="46" y="0" width="8" height="100" fill="{K}"/><rect x="34" y="10" width="32" height="7" rx="2" fill="{K}"/><rect x="34" y="74" width="32" height="7" rx="2" fill="{K}"/><rect x="41" y="50" width="18" height="40" rx="3" fill="{K}"/>'
 +''.join(f'<path d="M31 {y+9}L69 {y}" stroke="{K}" stroke-width="7.500" stroke-linecap="round"/><path d="M33 {y+8.500}L67 {y+.500}" stroke="{A}" stroke-width="1.600"/>' for y in range(20,68,13))+f'<circle cx="50" cy="2" r="6" fill="{K}"/><circle cx="50" cy="97" r="7" fill="{K}"/><circle cx="50" cy="97" r="2.600" fill="{A}"/></g>')
others=(f'<path d="M26 6Q40 2 54 6L60 54Q44 62 26 56Q20 30 26 6Z" fill="{K}"/><path d="M26 58Q46 66 64 56L92 66Q96 78 88 84H36Q24 78 26 58Z" fill="{K}"/><path d="M33 14Q41 11 48 14L52 46Q42 50 33 47Q29 30 33 14Z" fill="none" stroke="{A}" stroke-width="2.400"/><path d="M36 10L42 44M46 10L49 44M50 70L84 74" stroke="{A}" stroke-width="3"/><path d="M34 90H92" stroke="{K}" stroke-width="6"/>')
chip=(f'<rect x="22" y="22" width="56" height="56" rx="6" fill="{K}"/>'+''.join(f'<path d="M{a} 6V94M6 {a}H94" stroke="{K}" stroke-width="6" stroke-linecap="round"/>' for a in(32,44,56,68))
 +f'<rect x="28.500" y="28.500" width="43" height="43" rx="3" fill="none" stroke="{A}" stroke-width="2.400"/><path d="M54 33L37 53H48L45 67L63 46H52Z" fill="{A}"/>')
# An open cone filter on a bend of pipe: the pleats, the rubber ring, the cap.
intake=(f'<path d="M4 90V66Q4 44 26 44H40V68H32Q28 68 28 72V90Z" fill="{K}"/><path d="M0 82H32V93H0Z" fill="{K}"/><path d="M38 38H48V74H38Z" fill="{K}"/><path d="M47 34L86 20Q92 18 94 24Q99 56 94 88Q92 94 86 92L47 78Z" fill="{K}"/>'
 +''.join(f'<path d="M51 {56+a*3.6:.1f}L86 {56+a*6.4:.1f}" stroke="{A}" stroke-width="2.300" stroke-linecap="round"/>' for a in range(-4,5))+f'<path d="M43 42V70" stroke="{A}" stroke-width="2.200"/><path d="M5 87.500H27" stroke="{A}" stroke-width="2.200"/>')
ICON=dict(electronics=chip,intake=intake,muffler=muffler,brakes=brakes,engine=engine,drivetrain=drivetrain,turbo=turbo,suspension=suspension,tires=tires,others=others)
CAR=f'<path fill="{K}" d="M14 44Q14 34 26 32L44 20Q52 16 66 16Q82 16 92 30L108 34Q116 36 115 47H106A11 11 0 0 0 84 47H48A11 11 0 0 0 26 47H15Z"/><circle cx="37" cy="48" r="7.500" fill="{K}"/><circle cx="95" cy="48" r="7.500" fill="{K}"/>'
flag=''.join(f'<rect x="{12+i*15.2:.1f}" y="{12+j*15.2:.1f}" width="15.400" height="15.400" fill="{K}"/>' for i in range(5) for j in range(5) if (i+j)%2==0)
cup=f'<path fill="{K}" d="M27 12H73V20H90Q90 46 66 52Q62 60 55 63V74H66V82H72V90H28V82H34V74H45V63Q38 60 34 52Q10 46 10 20H27ZM18 27Q20 39 30 43Q27 35 27 27ZM82 27H73Q73 35 70 43Q80 39 82 27Z"/>'
TABS=[('map',f'<rect x="12" y="12" width="76" height="76" rx="7" fill="{K}"/>'+''.join(f'<rect x="{x}" y="{y}" width="19" height="19" rx="3" fill="{A}"/>' for x,y in((22,26),(46,26),(39,55),(63,55)))),
 ('home',f'<path fill="{K}" d="M50 9L92 56H78V92H60V64H40V92H22V56H8Z"/>'),('race',flag),('trophy',cup)]
DEFS=f'''<defs><style>@font-face{{font-family:L;src:url(data:font/woff2;base64,{label})}}text{{font-family:L}}</style>
<linearGradient id="type" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff"/><stop offset=".55" stop-color="#e6e8ea"/><stop offset="1" stop-color="#a9aeb4"/></linearGradient>
<linearGradient id="amber" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffc13d"/><stop offset="1" stop-color="#f29400"/></linearGradient>
<linearGradient id="red" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fb5a1c"/><stop offset="1" stop-color="#cf3200"/></linearGradient>
<linearGradient id="grey" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#83888e"/><stop offset="1" stop-color="#53575c"/></linearGradient>
<linearGradient id="silver" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f1f3f5"/><stop offset="1" stop-color="#a7acb2"/></linearGradient>
<filter id="ink" color-interpolation-filters="sRGB"><feColorMatrix values="0 0 0 0 .043  0 0 0 0 .043  0 0 0 0 .051  1 0 0 0 0"/></filter>
<filter id="soft" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="9"/></filter><filter id="drop" x="-30%" y="-30%" width="160%" height="170%"><feDropShadow dx="0" dy="5" stdDeviation="5" flood-color="#000" flood-opacity=".75"/></filter></defs>'''
def words(t,x,y,size,anchor='start',space=1.5,fill='url(#type)',halo=True):
    f=lambda e:f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" letter-spacing="{space}" {e}>{t.replace("&","&amp;")}</text>'
    return (f('fill="#000" stroke="#000" stroke-width="18" stroke-linejoin="round" opacity=".6" filter="url(#soft)"') if halo else '')+f(f'fill="#0a0c0f" stroke="#0a0c0f" stroke-width="{max(5,size*.11):.1f}" stroke-linejoin="round" transform="translate(0 2)"')+f(f'fill="{fill}"')
def plate(x,y,w,h,r,fill,edge=3): return f'<rect x="{x-edge}" y="{y-edge}" width="{w+2*edge}" height="{h+2*edge}" rx="{r+edge}" fill="#0a0a0c"/><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="url(#{fill})"/><rect x="{x+2}" y="{y+2}" width="{w-4}" height="{h-4}" rx="{r-1.5}" fill="none" stroke="#fff" stroke-opacity=".34" stroke-width="2"/>'
def tile(x,y,s,icon,fill='amber'): return f'<g filter="url(#drop)">{plate(x,y,s,s,s*.09,fill)}<g transform="translate({x+s*.08:.1f} {y+s*.08:.1f}) scale({s*.0084:.4f})">{icon}</g></g>'
def common(crumbs):
    out=[DEFS]; place={}
    for i,(n,art) in enumerate(TABS): x=268+i*92; out.append(tile(x,40,76,art)); place[n]=(x,40,x+76,116,12)
    x=W+40; step=232 # from the right edge: the last one is where we are
    for i in range(len(crumbs)-1,-1,-1):
        last=i==len(crumbs)-1; left=1920-420-(len(crumbs)-1-i)*step-60
        out.append(f'<!--{i}-->'); crumbs[i]=(crumbs[i],left,last)
    for t,left,last in crumbs: out.append(f'<g filter="url(#drop)"><rect x="{left-4}" y="46" width="{W-left+80}" height="62" rx="31" fill="#0a0a0c"/><rect x="{left}" y="50" width="{W-left+80}" height="54" rx="27" fill="url(#{"red" if last else "grey"})"/></g>'+words(t,left+30,94,46,halo=False,fill='#fff' if last else '#eceef0'))
    out.append(words('TUNING',960,266,166,'middle',3))
    by=966; out.append(f'<rect y="{by}" width="{W}" height="{H-by}" fill="#07090c" fill-opacity=".86"/><rect y="{by}" width="{W}" height="3.500" fill="#f0a024"/>')
    out.append(f'<g transform="translate(262 {by+16})" filter="url(#drop)"><rect width="150" height="82" rx="12" fill="url(#amber)"/><g transform="translate(75 41) scale(-1 1)"><circle cx="-18" cy="-24" r="7" fill="{K}"/><path d="M-44-6L-34-16L-20-14L-10-4L0-5M-21-13L-28 5L-16 12L-19 26M-28 5L-34 15L-48 15" fill="none" stroke="{K}" stroke-width="7" stroke-linecap="round" stroke-linejoin="round"/><path fill="{K}" d="M8-7H34V-19L58-1L34 17V5H8Z"/></g></g>'); place['exit']=(262,by+16,412,by+98,12)
    out.append(f'<text x="604" y="{by+70}" font-size="42" fill="url(#type)">DAYS</text><circle cx="736" cy="{by+56}" r="27" fill="url(#amber)"/><text x="736" y="{by+69}" font-size="36" text-anchor="middle" fill="{K}">Cr</text><g transform="translate(1078 {by+22})"><rect width="128" height="70" rx="12" fill="url(#amber)"/>{CAR}</g>')
    return out,place
DEP=[('muffler','EXHAUST',0x70C,[('HEADERS & EXHAUST',0x70B)]),('brakes','BRAKES',0,[('BRAKES',0x6EB),('BRAKE BALANCE CONTROLLER',0x6EC)]),
 ('engine','ENGINE',0,[('FORGED INTERNALS',0x700),('PORT & POLISH',0x705),('FUEL',0x1FFDE),('TIMING KIT',0x1FFD0),('NA TUNE-UP',0x702),('DISPLACEMENT',0x701),('IGNITION',0x1FFDD),('WATER PUMP',0x1FFCF)]),
 ('drivetrain','DRIVETRAIN',0,[('TRANSMISSION',0x6F5),('CLUTCH',0x6EF),('FOR PROFESSIONALS',0x6FC),('FLYWHEEL',0x6F4),('DRIVESHAFT',0x6FE)]),
 ('turbo','TURBO',0,[('TURBO KITS',0x725),('INTERCOOLER',0x723)]),('suspension','SUSPENSION',0,[('SUSPENSION KITS',0x717),('FOR PROFESSIONALS',0x715)]),
 ('tires','TIRES',0,[('SPORTS TIRES',0x71F),('RACING SLICK TIRES',0x71B),('DIRT RACING TIRES',0x71A),('FOR PROFESSIONALS',0x719)]),
 ('others','OTHERS',0,[('WEIGHT REDUCTION',0x711),('RACING MODIFICATION',0x70D)])]
def hub():
    out,place=common(['SHOP','TUNE UP'])
    out.append(f'<g filter="url(#drop)">{plate(750,292,420,56,28,"red")}</g>'+words('PARTS LINEUP',960,337,46,'middle',2,'#fff',False))
    s=164; pitch=250
    tiles=[(d[0],d[1],0x1FFE0+i) for i,d in enumerate(DEP)]; tiles.insert(7,('electronics','ELECTRONICS',0x1FFDF)); tiles.insert(0,('intake','INTAKE',0x1FFD1)) # five over five
    for i,(icon,name,to) in enumerate(tiles):
        x=960+(i%5-2)*pitch-s/2; y=(381,632)[i//5]
        out.append(tile(x,y,s,ICON[icon])+words(name,x+s/2,y+s+43,46,'middle',1.2)); place[f'{to}']=(x,y,x+s,y+s,14)
    wrench=f'<path fill="{K}" d="M86 24L72 38L62 36L60 26L74 12Q56 6 46 20Q41 29 45 40L16 78Q8 90 18 98Q28 105 37 94L62 55Q76 58 84 47Q91 36 86 24Z"/>'
    for t,to,x,art in(('SERVICE',0x1FFE8,960-138,wrench),):
        out.append(f'<g filter="url(#drop)">{plate(x,884,276,58,29,"amber")}<g transform="translate({x+22} {884+5}) scale(.46)">{art}</g></g><text x="{x+158}" y="928" font-size="44" text-anchor="middle" letter-spacing="2" fill="{K}">{t}</text>'); place[f'{to}']=(x,884,x+276,942,29)
    return out,place,[]
def department(i):
    icon,name,_,rows=DEP[i]; out,place=common(['SHOP','TUNE UP',name])
    x0=688; out.append(f'<g filter="url(#drop)"><rect x="{x0+60}" y="372" width="482" height="70" rx="35" fill="#0a0a0c"/><rect x="{x0+60}" y="375" width="478" height="64" rx="32" fill="url(#red)"/></g>'
      +f'<g filter="url(#drop)"><rect x="{x0-6}" y="302" width="150" height="150" rx="16" fill="url(#red)"/></g>'+tile(x0,308,138,ICON[icon].replace(A,'#c9cdd1'),'silver')+words(name,x0+166,360,52)+words('PARTS LINEUP',x0+166,424,50,'start',2,'#fff',False))
    two=len(rows)>4; step={1:80,2:92,3:86,4:84}[min(4,max(1,(len(rows)+1)//2+1 if two else len(rows)))]; left=(len(rows)+1)//2; hl=[]
    if two: step=92
    for k,(t,to) in enumerate(rows):
        col=k//left if two else 0; r=k%left if two else k; x=(430 if col==0 else 1050) if two else 700; y=(566 if two else 560)+r*step
        out.append(f'<circle cx="{x}" cy="{y}" r="21" fill="#0a0a0c"/><circle cx="{x}" cy="{y}" r="17" fill="url(#amber)"/><circle cx="{x}" cy="{y}" r="15.500" fill="none" stroke="#fff" stroke-opacity=".34" stroke-width="2"/>'+words(t,x+44,y+21,60,'start',1.6))
        place[f'{to}']=(x-22,y-26,x+22,y+26,0); hl.append((to,x-34,y-37,560 if two else 700))
    return out,place,hl
o=Path(OUT); o.mkdir(exist_ok=True)
(o/'icons.json').write_text(json.dumps(ICON))
m=lambda q:[round((q[0]-240)/2.8125),round(q[1]/2.25),round((q[2]-240)/2.8125),round(q[3]/2.25)]
res=[]
for i in range(9):
    out,place,hl=hub() if not i else department(i-1)
    (o/f'{i}.svg').write_text(f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{W}" height="{H}" viewBox="0 0 {W} {H}">'+''.join(out)+'</svg>')
    hl={str(t):(x,y,w) for t,x,y,w in hl}
    res.append(dict(page=0x1FFFE if not i else 0x1FFE0+i-1,places={k:dict(item=m(v),box=[round(z) for z in((hl[k][0],hl[k][1],hl[k][0]+hl[k][2],hl[k][1]+74,0) if k in hl else v)]) for k,v in place.items()}))
(o/'pages.json').write_text(json.dumps(res,indent=0))
