# The GT-mode map after the disc's own: its streets, water, frame, signs and lettering drawn again as lines, with every place of
# ours. Writes map.svg (1920 x 1080, the menus' 512 x 480 frame is x 240 .. 1680) and places.json.
#   make_map.py <Anton woff2> <out folder>
import base64, json, sys
from pathlib import Path
FONT,OUT=sys.argv[1:3]; W,H=1920,1080
# The name's mark (logo.svg beside this file), 620 wide under the frame.
MARK=(Path(__file__).with_name('logo.svg').read_text()).replace('<svg ','<svg x="650" y="946" width="620" height="74" ',1)
FX0,FY0,FX1,FY1=262,42,1658,912                       # the orange frame
X=lambda x:FX0+(x-120)*(FX1-FX0)/(1885-120); Y=lambda y:FY0+(y-128)*.80   # from the traced picture of the disc's map
def curve(p,closed=False,k=.16):
    p=[(X(a),Y(b)) for a,b in p]; n=len(p); g=(lambda i:p[i%n]) if closed else (lambda i:p[max(0,min(n-1,i))])
    d=f'M{p[0][0]:.1f} {p[0][1]:.1f}'
    for i in range(n if closed else n-1):
        a,b,c,e=g(i-1),g(i),g(i+1),g(i+2)
        d+=f'C{b[0]+(c[0]-a[0])*k:.1f} {b[1]+(c[1]-a[1])*k:.1f} {c[0]-(e[0]-b[0])*k:.1f} {c[1]-(e[1]-b[1])*k:.1f} {c[0]:.1f} {c[1]:.1f}'
    return d+('Z' if closed else '')
def straight(p): return 'M'+'L'.join(f'{X(a):.1f} {Y(b):.1f}' for a,b in p)
big=[[(-400,520),(5,438),(270,405),(400,392),(560,375),(800,350),(910,283),(1000,258),(1140,240)],[(320,-20),(335,50),(385,85),(500,140),(610,190),(780,258)],
 [(1150,-20),(1205,65),(1330,90),(1440,130),(1560,185),(1640,222),(1780,250),(1880,325),(2400,560)],[(1600,-20),(1550,30),(1480,140),(1420,270)],[(500,500),(590,490),(700,468),(960,440),(1120,425),(1290,405),(1450,370)],
 [(-60,1140),(130,1060),(240,1005),(400,945),(560,890),(720,850),(920,765),(1110,698),(1290,675),(1560,660),(1800,615),(1990,580),(2400,500)],[(740,-20),(770,130),(780,258),(800,350),(820,478),(835,560)],[(1085,250),(1100,470),(1120,600),(1160,750)]]
roads=[[(205,100),(380,80),(560,62),(780,43),(980,22),(1060,8)],[(820,76),(960,58),(1120,42)],[(965,108),(1200,85),(1230,70),(1560,20)],[(210,185),(250,180),(380,170)],[(-400,250),(-40,200),(130,160),(390,140)],
 [(445,157),(560,145),(780,135)],[(550,318),(690,305),(910,283)],[(500,500),(590,498),(815,478),(970,462)],[(-400,640),(0,570),(155,550),(300,535),(460,515)],[(370,680),(560,650),(735,632),(840,622)],
 [(-400,800),(80,748),(370,728),(520,715),(650,692),(950,662),(1110,640),(1350,615)],[(-400,870),(5,820),(370,775),(520,757),(780,748),(860,745),(840,622),(825,560)],[(370,800),(465,795),(540,785)],[(1120,545),(1330,520)],[(1120,515),(1290,485),(1490,465),(1640,440),(1990,395),(2400,340)],
 [(1110,490),(1290,470),(1450,455)],[(1110,595),(1350,570)],[(1500,530),(1770,500),(1990,475),(2400,430)],[(1500,600),(1640,575),(1990,545),(2400,480)],[(1160,750),(1440,725),(1580,728),(1740,700)],
 [(1420,820),(1550,808),(1740,732),(1735,665),(1870,625),(1990,602),(2400,535)],[(1150,190),(1380,168),(1470,150),(1650,140),(1990,120)],[(1100,285),(1240,268),(1370,290),(1590,262)],[(1480,225),(1640,212)],[(1770,255),(1880,235),(1990,228),(2400,250)],[(1640,350),(1820,325),(1990,300),(2400,290)],
 [(335,50),(480,-20)],[(10,135),(130,265),(230,385)],[(130,165),(250,310),(330,400)],[(-200,470),(5,340),(130,240),(215,180),(250,150)],[(-60,470),(5,415),(130,310),(250,215)],[(370,500),(440,590),(560,700)],[(400,395),(490,470),(560,485)],[(460,392),(560,485)],[(950,505),(1040,420),(1080,360),(1140,345),(1240,345),(1400,330)],
 [(390,950),(560,900),(720,862),(830,825),(910,800),(1000,790)],[(830,825),(900,845),(820,885),(700,915)],[(-20,1095),(120,1040),(380,950),(450,958),(540,930),(690,918)],[(455,850),(540,840),(600,830),(610,800),(600,750)],[(455,850),(480,915)],[(370,680),(365,790),(360,900),(385,950)],
 [(75,575),(90,740),(115,900),(140,1000),(155,1055)],[(-400,610),(75,575),(145,570),(165,660),(240,680),(370,680)],[(130,265),(130,385),(160,540),(145,570)],[(380,85),(385,135),(410,390),(430,500),(470,680),(490,790),(500,830)],
 [(430,-20),(440,60),(500,60),(530,170),(550,318),(565,485)],[(545,-20),(555,60),(575,200),(610,410)],[(585,-20),(600,60),(620,190)],[(690,-20),(700,50),(730,235)],[(815,-20),(822,76),(782,160)],[(560,645),(590,760)],[(650,690),(662,745)],
 [(740,470),(750,560)],[(910,283),(925,430),(935,530)],[(870,435),(885,540)],[(1120,-20),(1140,150),(1165,300),(1190,420)],[(980,22),(1000,258)],[(1160,490),(1190,650),(1225,815)],[(1205,480),(1235,640),(1262,800)],[(1245,480),(1270,620),(1290,805)],[(1290,475),(1340,620),(1355,720)],[(1320,480),(1365,610),(1400,660),(1440,725)],
 [(1300,-20),(1330,90),(1345,200),(1370,290),(1385,400)],[(1450,-20),(1480,140)],[(1430,370),(1460,470),(1490,580),(1510,700),(1530,810)],[(1490,490),(1510,600),(1540,700),(1590,790)],[(1560,455),(1610,560),(1640,760)],[(1640,440),(1670,570),(1700,740)],[(1740,425),(1770,500),(1800,615)],[(1620,-20),(1690,40),(1700,140),(1712,165)],
 [(1870,235),(1895,330),(1930,480),(1950,590)],[(-400,960),(5,905),(115,895),(300,880),(455,850)],[(-400,1000),(5,935),(115,920),(220,960),(225,870),(200,745)],[(-400,1090),(5,1050),(90,1035),(75,975),(140,970)],[(250,610),(240,680),(250,790)],[(120,610),(135,740)],
 [(-110,-20),(-90,200),(-50,470),(-20,700),(10,900),(40,1045)],[(-260,-20),(-230,250),(-190,560),(-160,830),(-120,1090)],[(-400,60),(-260,40),(-110,30),(40,30)],[(-400,380),(-240,330),(-70,320),(40,310)],[(-190,560),(-130,620),(5,740)],
 [(2000,240),(2040,400),(2080,570)],[(2160,235),(2190,400),(2215,545)],[(2300,235),(2330,390),(2350,520)],[(1990,300),(2100,440),(2215,545)]]
grey=[([(-400,650),(5,620),(150,615),(230,590),(270,510),(300,440),(400,380),(560,388),(670,380),(900,350),(1030,335),(1230,318),(1370,260),(1460,150),(1540,100),(1700,75),(1780,30),(1800,-20)],6),([(300,440),(295,520),(310,570),(350,605),(440,590),(520,640)],4.5),
 ([(955,-20),(970,60),(990,180),(985,270),(1010,340),(1025,480),(1040,560)],8),([(1045,-20),(1085,120),(1100,330),(1125,430)],6),([(1070,-20),(1105,120),(1125,330),(1150,430)],6),([(1460,150),(1390,165),(1385,205),(1420,215),(1435,270),(1445,345)],4.5),([(985,270),(1040,325),(1120,322)],4.5)]
river=[[(-400,110),(5,128),(130,135),(200,175),(270,235),(285,300),(330,420),(470,510),(580,570),(740,558),(900,535),(1000,505),(1100,468),(1200,462),(1310,460),(1350,500),(1360,610),(1410,665),(1412,900)],[(105,-20),(140,60),(180,115),(200,175)]]
stream=[[(1310,460),(1450,385),(1500,345),(1580,330),(1600,260),(1640,210),(1660,150),(1720,100),(1840,80)]]
bay=[(-420,1130),(-200,1125),(5,1105),(70,1112),(130,1100),(200,1080),(290,1025),(420,988),(460,1010),(540,997),(548,1050),(600,1058),(830,1032),(890,1035),(903,990),(885,945),(895,925),(905,955),(920,940),(922,885),(955,860),(1100,855),(1270,828),(1300,872),(1400,895),(1432,905),(1455,985),(1500,1000),(1522,1060),(1550,1095),(1566,1070),(1540,925),(1552,905),(1566,925),(1588,1022),(1650,1015),(1662,980),(1645,910),(1572,862),(1580,825),(1602,832),(1612,850),(1640,828),(1642,800),(1712,765),(1732,782),(1818,890),(1836,872),(1748,765),(1752,702),(1802,690),(1870,632),(1990,618),(2150,590),(2420,545),(2420,1500),(-420,1500)]
lagoon=[(552,992),(568,942),(640,935),(760,945),(838,932),(852,948),(830,975),(700,978),(610,995)]
mole=[(1140,938),(1300,915),(1400,908),(1400,922),(1300,930),(1142,953)]
north=[(1825,-40),(1830,40),(1868,75),(1905,95),(1922,170),(2000,195),(2200,205),(2420,180),(2420,-60)]
quay=[[(1890,20),(1980,95),(1950,60),(1988,55)]]
def scene():
    o=[]; a=o.append; stroke=lambda d,c,w,x='':a(f'<path fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round" {x} d="{d}"/>')
    a('<rect width="1920" height="1080" fill="#000"/>')
    r=' '.join(curve(p) for p in roads); b=' '.join(curve(p) for p in big)
    for d,w in((r,3.2),(b,5)): stroke(d,'#1b2030',w+1.5,'transform="translate(2.500 3)"')
    stroke(r,'#a86c08',3.2); stroke(b,'#c98508',5)
    rv=' '.join(curve(p,k=.17) for p in river); st=' '.join(curve(p) for p in stream)
    for d,w in((rv,20),(st,12)): stroke(d,'#000',w+15); stroke(d,'#a86c08',w+9); stroke(d,'#000',w+4.5)
    for d,w in((rv,20),(st,12)): stroke(d,'#3b495b',w)
    water=curve(bay,True,.12)+curve(north,True,.1)+curve(lagoon,True); stroke(water,'#000',13); a(f'<path fill="#3b495b" stroke="#b27409" stroke-width="3.400" d="{water}"/>')
    a(f'<path fill="#000" stroke="#b27409" stroke-width="3" d="{curve(mole,True,.1)}"/>')
    for p in quay: stroke(curve(p),'#b27409',13); stroke(curve(p),'#000',7)
    for p,w in grey: stroke(curve(p),'#000',w+5); stroke(curve(p),'#85868a',w)
    for p in (roads[17],roads[14],big[0],big[5]): stroke(curve(p),'#a86c08' if p in roads else '#c98508',3.2 if p in roads else 5)
    return ''.join(o)
# ---- the signs: a box of 100 x 145 (the disc's 29 x 42 pixels, which a 4:3 screen shows .8 as high), flat colours, a black edge
Q=.8
K='#050505'; AMBER,ORANGE,RED,WHITE='#f39c00','#dc5a00','#cc0205','#e9e9e9'
def car(cx,y,s,f=AMBER): return f'<g transform="translate({cx} {y}) scale({s})"><path fill="{K}" d="M-21-2L-15-19Q-14-23-9-23H9Q14-23 15-19L21-2Q28 0 28 8V19H22V28H12V19H-12V28H-22V19H-28V8Q-28 0-21-2Z"/><path fill="{f}" d="M-15-3L-11-15Q-10-18-7-18H7Q10-18 11-15L15-3Z"/><circle cx="-18" cy="8" r="4.300" fill="{f}"/><circle cx="18" cy="8" r="4.300" fill="{f}"/></g>'
city=f'<path fill="{K}" d="M12 122V36L24 18L36 30V84H46V52L54 42L63 52V88H70V66L79 56L88 66V122Z"/>'
flag=''.join(f'<rect x="{12+i*15.2:.1f}" y="{16+j*18.8:.1f}" width="15.400" height="19" fill="{K}"/>' for i in range(5) for j in range(6) if (i+j)%2==0)
drop=lambda x,y,s=1:f'<path fill="{K}" transform="translate({x} {y}) scale({s})" d="M0-20Q3-6 9 3Q13 15 0 18Q-13 15-9 3Q-3-6 0-20Z"/>'
spokes=''.join(f'<path transform="rotate({i*60} 50 72)" d="M50 72L38 40Q50 34 62 40Z" fill="{K}"/>' for i in range(6))
ART={
 'wash':(AMBER,drop(24,38)+drop(50,38)+drop(76,38)+car(50,98,1.18)),
 'dyno':(AMBER,f'<path d="M16 18V62H86" fill="none" stroke="{K}" stroke-width="6"/><path d="M24 55C40 54 44 28 62 24S78 26 85 30" fill="none" stroke="{K}" stroke-width="6.500" stroke-linecap="round"/>'+car(50,96,1.02)+f'<circle cx="30" cy="128" r="6" fill="{K}"/><circle cx="70" cy="128" r="6" fill="{K}"/>'),
 'city':(ORANGE,city),
 'two':(ORANGE,f'<path fill="{K}" d="M14 66V30L26 16L37 28V50H46V36L55 26L64 36V54H70V42L79 34L87 42V66Z"/><text x="50" y="132" font-size="66" text-anchor="middle" fill="{K}">2</text>'),
 'wheel':(AMBER,f'<ellipse cx="50" cy="72.500" rx="42" ry="50" fill="{K}"/><ellipse cx="50" cy="72.500" rx="35.500" ry="43" fill="{AMBER}"/><g transform="translate(0 -14.500) scale(1 1.200)">{spokes}</g><ellipse cx="50" cy="72.500" rx="13" ry="15.500" fill="{AMBER}"/><ellipse cx="50" cy="72.500" rx="5" ry="6" fill="{K}"/>'),
 'body':(AMBER,f'<path fill="{K}" d="M46 24H84L78 48H70V57H84Q89 57 89 62V76H85L81 122H62L60 78H42V74L31 70V61L42 57H59V48H52Z"/><path d="M52 78Q46 92 56 104" fill="none" stroke="{K}" stroke-width="5.500"/>'+''.join(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{K}"/>' for x,y,r in((21,65,4),(11,54,3.6),(11,76,3.6),(21,83,3.4),(20,46,3.4),(11,96,3.2),(10,35,3)))),
 'race':(WHITE,flag),
 'home':(RED,f'<path fill="{K}" d="M50 14L90 80H76V130H60V90H40V130H24V80H10Z"/>'),
 'license':(RED,f'<path fill="{K}" d="M45 20H55L70 106H30Z"/><path d="M37 62H63M33 85H67" stroke="{RED}" stroke-width="7"/><path fill="{K}" d="M14 110H86L91 127H9Z"/>'),
 'garage':(AMBER,f'<path fill="{K}" d="M50 16L91 48V62H81V128H74V66H26V128H19V62H9V48Z"/><rect x="30" y="74" width="40" height="6" fill="{K}"/>'+car(50,104,.86)),
 'used':(AMBER,f'<path fill="{K}" d="M34 16H88V58H34L14 37Z"/><circle cx="31" cy="37" r="5" fill="{AMBER}"/><text x="63" y="52" font-size="37" text-anchor="middle" fill="{AMBER}">$</text>'+car(50,98,1.18)),
 'circuits':(RED,f'<path d="M22 116L17 80L31 60L24 32L44 20L64 32L61 58L72 74L84 66L86 98L68 118Z" fill="none" stroke="#fff" stroke-width="9.500" stroke-linejoin="round"/><path d="M45 104V131" stroke="{K}" stroke-width="7"/>'),
 'test':(AMBER,f'<ellipse cx="50" cy="72.500" rx="41" ry="49" fill="{K}"/>'+''.join(f'<path transform="translate(50 72.500) scale(1 1.200) rotate({i*30})" d="M0-39V-{27 if i%3==0 else 33}" stroke="{AMBER}" stroke-width="{5 if i%3==0 else 3}"/>' for i in range(12))+f'<path d="M50 74L72 36" stroke="{AMBER}" stroke-width="6.500"/><circle cx="50" cy="74" r="9" fill="{AMBER}"/>'),
'menu':(AMBER,f'<path stroke="{K}" stroke-width="7" stroke-linecap="round" d="M16 38H84M16 73H84M16 108H84"/>'+''.join(f'<circle cx="{x}" cy="{y}" r="13" fill="{K}"/><circle cx="{x}" cy="{y}" r="5.5" fill="{AMBER}"/>' for x,y in ((62,38),(34,73),(66,108)))),
'save':(AMBER,f'<path fill="{K}" d="M12 24H74L88 41V121H12Z"/><rect x="30" y="24" width="38" height="33" fill="{AMBER}"/><rect x="53" y="29" width="9" height="22" fill="{K}"/><rect x="24" y="70" width="52" height="51" fill="{AMBER}"/><path d="M32 85H68M32 97H68M32 109H56" stroke="{K}" stroke-width="5.500"/>'),
 'load':(AMBER,f'<path fill="{K}" d="M10 46V120H84L95 68H86V54H50L41 40H10Z"/><path d="M17 112L29 74H88" fill="none" stroke="{AMBER}" stroke-width="5"/><path fill="{AMBER}" d="M58 78L76 95H65V112H51V95H40Z"/><path fill="{K}" d="M62 12L80 30H69V48H55V30H44Z"/>'),
 'workshop':(AMBER,car(50,58,1.02)+f'<path d="M13 22V126M87 22V126M13 92H87" stroke="{K}" stroke-width="8" fill="none"/><path d="M4 126H27M73 126H96" stroke="{K}" stroke-width="8"/>'),
 'tuning':(AMBER,f'<path fill="{K}" d="M87 34L72 52L61 49L59 36L73 17Q55 11 45 28Q40 39 44 53L15 101Q7 116 17 126Q28 134 38 120L63 72Q77 76 85 62Q92 48 87 34Z"/><circle cx="26" cy="113" r="6.500" fill="{AMBER}"/>')}
N=.92   # the usual size: 92 x 107
SIGNS=[('dyno','dyno','DYNO',362,130,N),('north','city','NORTH CITY',806,120,N),('wheel','wheel','WHEEL SHOP',1082,158,N),('body','body','BODY SHOP',1302,130,N),('east','city','EAST CITY',1526,146,N),
 ('west','city','WEST CITY',372,392,N),('race','race','GO RACE',676,372,1.08),('home','home','HOME',974,384,1.24),('license','license','LICENSE',1258,380,N),('garage','garage','ADRIAN\'S GARAGE',1504,404,N),
 ('used','used','USED CARS',378,640,N),('circuits','circuits','CIRCUITS',640,622,N),('tuning','tuning','TUNING',944,650,N),('south','city','SOUTH CITY',1240,632,N),('workshop','workshop','WORKSHOP',516,794,N),('test','test','QUARTER MILE',742,794,N),('save','save','SAVE',1062,804,.82),('load','load','LOAD',1192,804,.82),('menu','menu','GAME MENU',1352,804,.82)]
PAIR=set()  # this version has one district in every city; T=.70
def words(t,x,y,size): 
    at=lambda e,dx=0,dy=0:f'<text x="{x+dx}" y="{y+dy}" font-size="{size}" text-anchor="middle" letter-spacing=".8" {e}>{t}</text>'
    return at('fill="#000" stroke="#000" stroke-width="9" stroke-linejoin="round" opacity=".8"',2,3)+at('fill="#55585c"',2,2.5)+at('fill="url(#metal)"')
def plate(icon,x,y,s):
    base,art=ART[icon]; rim=f'<rect x="-4" y="-4" width="108" height="153" rx="14" fill="none" stroke="{WHITE}" stroke-width="4"/>' if icon=='race' else ''
    return f'<g transform="translate({x:.1f} {y:.1f}) scale({s} {s*Q:.3f}) translate(-50 -72.500)"><rect x="-7" y="-7" width="114" height="159" rx="17" fill="#000"/>{rim}<rect width="100" height="145" rx="11" fill="{base}"/>{art}</g>'
o=[]; place={}
for n,icon,t,x,y,s in SIGNS:
    size={'home':64,'race':50}.get(n,42); low=y+72.5*s*Q+size*.95+7
    if n in PAIR:
        a,b=x-36,x+49; yb=y+72.5*(s-T)*Q; o+= [plate('city',a,y,s),plate('two',b,yb,T)]
        place[n]=(a-50*s,y-72.5*s*Q,a+50*s,y+72.5*s*Q); place[n+'2']=(b-50*T,yb-72.5*T*Q,b+50*T,yb+72.5*T*Q)
    else: o.append(plate(icon,x,y,s)); place[n]=(x-50*s,y-72.5*s*Q,x+50*s,y+72.5*s*Q)
    o.append(words(t,x,round(low,1),size))
ex,ey=1566,850; place['exit']=(ex-72,ey-38,ex+72,ey+38)
o.append(f'<g transform="translate({ex} {ey})"><rect x="-77" y="-43" width="154" height="86" rx="9" fill="#000"/><rect x="-72" y="-38" width="144" height="76" rx="6" fill="{AMBER}"/><rect x="-66" y="-32" width="132" height="64" rx="3" fill="none" stroke="{K}" stroke-width="3"/><circle cx="-24" cy="-20" r="6.500" fill="{K}"/><path d="M-49-3L-40-12L-27-10L-17-1L-8-2M-28-9L-34 7L-22 13L-25 26M-34 7L-40 16L-53 16" fill="none" stroke="{K}" stroke-width="6.500" stroke-linecap="round" stroke-linejoin="round"/><path fill="{K}" d="M4-5H32V-17L58 0L32 17V5H4Z"/></g>')
sc=scene(); b64=lambda f:base64.b64encode(Path(f).read_bytes()).decode(); lw=285; lh=lw*(74*2.25)/(216*2.8125)
svg=f'''<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{W}" height="{H}" viewBox="0 0 {W} {H}"><defs><style>@font-face{{font-family:L;src:url(data:font/woff2;base64,{b64(FONT)})}}text{{font-family:L}}</style>
<linearGradient id="metal" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#d9dadb"/><stop offset=".5" stop-color="#c3c4c6"/><stop offset="1" stop-color="#98999c"/></linearGradient>
<clipPath id="in"><rect x="{FX0}" y="{FY0}" width="{FX1-FX0}" height="{FY1-FY0}"/></clipPath><linearGradient id="low" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000"/></linearGradient></defs>
<g id="city">{sc}</g><rect width="{W}" height="{H}" fill="#000" opacity=".62"/><rect y="{FY1-40}" width="{W}" height="42" fill="url(#low)"/><rect y="{FY1}" width="{W}" height="{H-FY1}" fill="#000"/>
<g clip-path="url(#in)"><use xlink:href="#city"/></g><rect x="{FX0}" y="{FY0}" width="{FX1-FX0}" height="{FY1-FY0}" fill="none" stroke="#5a3c04" stroke-width="10"/><rect x="{FX0}" y="{FY0}" width="{FX1-FX0}" height="{FY1-FY0}" fill="none" stroke="#e39a10" stroke-width="5.500"/>
{''.join(o)}{MARK}<text x="960" y="1062" font-size="24" text-anchor="middle" letter-spacing="1" fill="#c9d0dc">Car Enthusiast Game. Unofficial fan mod</text></svg>'''
O=Path(OUT); O.mkdir(exist_ok=True); (O/'map.svg').write_text(svg)
(O/'places.json').write_text(json.dumps({n:[round((a-240)/2.8125),round(b/2.25),round((c-240)/2.8125),round(d/2.25)] for n,(a,b,c,d) in place.items()}))
