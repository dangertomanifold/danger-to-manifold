# The Lock-Up (My Home), the garage's list, the game's status and the Tuning Shop's pages in the rally-sticker style: one page of 1920 x 1080 for each, in
# English and in Polish. The items' places do not change: they are read from home_pages.h and tuning_pages.h.
#   strony.py <folder with archivo-*-standard-italic.woff2> <source tree> <out folder>
import re, sys
from pathlib import Path
ARC,SRC,OUT=sys.argv[1],Path(sys.argv[2]),Path(sys.argv[3]); OUT.mkdir(exist_ok=True,parents=True); W,H=1920,1080
K,BLUE,RED,TEAL,VIOLET,YELLOW,WHITE,BACK='#11141c','#1459e6','#ec2a30','#12b5b0','#5b35c9','#ffc51f','#ffffff','#eef1f6'
art={}; exec(re.search(r"^rot=.*?^CAR=",(SRC/'tools/art/make_tuning_pages.py').read_text(),re.S|re.M)[0][:-4],dict(K=K,A=WHITE),art); ICON=art['ICON']
CSS=f"""@font-face{{font-family:Arc;font-weight:100 900;font-stretch:62% 125%;font-style:italic;unicode-range:U+0000-00FF,U+2000-206F;src:url(file://{ARC}/archivo-latin-standard-italic.woff2)}}@font-face{{font-family:Arc;font-weight:100 900;font-stretch:62% 125%;font-style:italic;unicode-range:U+0100-02BA;src:url(file://{ARC}/archivo-latin-ext-standard-italic.woff2)}}
*{{margin:0}}body{{width:1920px;height:1080px;overflow:hidden}}svg{{display:block}}text{{font-family:Arc;font-style:italic;font-weight:900;font-stretch:112%}}"""
PL={'The Lock-Up':'Dziupla','Garage':'Garaż','Units':'Jednostki','Game Status':'Status gry','Achievements':'Osiągnięcia','Licenser Credits':'Licencje','cars':'aut','47 to unlock':'47 do zdobycia','Trademarks':'Znaki towarowe','Days':'Dzień',
'Complete':'Ukończone','Prize money total':'Suma nagród','Total races':'Wyścigi','Total wins':'Wygrane','Average win ratio':'Skuteczność','Average ranking':'Średnie miejsce','Cars owned':'Auta w garażu','Value of cars owned':'Wartość aut','Licence':'Licencja',
'Shop':'Sklep','Tune Up':'Tuning','Parts lineup':'Części','Service':'Serwis','Intake':'Dolot','Exhaust':'Wydech','Brakes':'Hamulce','Engine':'Silnik','Drivetrain':'Napęd','Suspension':'Zawieszenie','Tires':'Opony','Electronics':'Elektronika','Others':'Inne',
'Headers & Exhaust':'Kolektory i wydech','Brake Balance Controller':'Korektor hamulców','Forged Internals':'Kuty dół','Port & Polish':'Porting głowicy','Fuel':'Paliwo','Timing Kit':'Rozrząd','NA Tune-up':'Wolnossące','Displacement':'Pojemność','Ignition':'Zapłon','Water Pump':'Pompa wody',
'Transmission':'Skrzynia','Clutch':'Sprzęgło','For Professionals':'Dla zawodowców','Flywheel':'Koło zamachowe','Driveshaft':'Wał napędowy','Turbo Kits':'Zestawy turbo','Suspension Kits':'Zestawy zawieszenia','Sports Tires':'Sportowe','Racing Slick Tires':'Wyścigowe slicki','Dirt Racing Tires':'Szutrowe','Weight Reduction':'Odchudzanie','Racing Modification':'Wyścigowe nadwozie'}
T=dict(Turbo='Turbo',Tuning='Tuning'); LANG='en'
tr=lambda s:(PL.get(s,s) if LANG=='pl' else s).replace('&','&amp;')
def text(x,y,s,size,fill=K,e=''): return f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{fill}" {e}>{s}</text>'
MID='text-anchor="middle"'; END='text-anchor="end"'
RIM='stroke="#fff" stroke-width="10" stroke-linejoin="round" paint-order="stroke"'
def box(x,y,w,h,fill,away=7,r=12,b=5): return (f'<rect x="{x+away}" y="{y+away}" width="{w}" height="{h}" rx="{r}" fill="{K}"/>' if away else '')+f'<rect x="{x+b/2}" y="{y+b/2}" width="{w-b}" height="{h-b}" rx="{r-b/2}" fill="{fill}" stroke="{K}" stroke-width="{b}"/>'
def lean(x,y,w,h,fill,away=6,b=4,k=.2): # a leaning plate
    d=h*k; p=lambda o:f'M{x+d+o} {y+o}H{x+w+o}L{x+w-d+o} {y+h+o}H{x+o}Z'
    return (f'<path d="{p(away)}" fill="{K}" stroke="{K}" stroke-width="{b}" stroke-linejoin="round"/>' if away else '')+f'<path d="{p(0)}" fill="{fill}" stroke="{K}" stroke-width="{b}" stroke-linejoin="round"/>'
def fit(s,size,room,wide=.72): return min(size,room/(len(s.replace('&amp;','&'))*wide)) # near enough for these words
flag=''.join(f'<rect x="{12+i*15.2:.1f}" y="{12+j*15.2:.1f}" width="15.4" height="15.4"/>' for i in range(5) for j in range(5) if (i+j)%2==0)
CUP='M27 12H73V20H90Q90 46 66 52Q62 60 55 63V74H66V82H72V90H28V82H34V74H45V63Q38 60 34 52Q10 46 10 20H27ZM18 27Q20 39 30 43Q27 35 27 27ZM82 27H73Q73 35 70 43Q80 39 82 27Z'
TABS=['<path fill-rule="evenodd" d="M19 12H81Q88 12 88 19V81Q88 88 81 88H19Q12 88 12 81V19Q12 12 19 12ZM22 26V45H41V26ZM46 26V45H65V26ZM39 55V74H58V55ZM63 55V74H82V55Z"/>','<path d="M50 9L92 56H78V92H60V64H40V92H22V56H8Z"/>',flag,f'<path d="{CUP}"/>']
def tabs(x,y,w,h,step): return ''.join(box(x+i*step,y,w,h,BLUE,5,10,4)+f'<svg x="{x+i*step+w*.14}" y="{y+(h-w*.72)/2}" width="{w*.72}" height="{w*.72}" viewBox="0 0 100 100"><g fill="#fff">{g}</g></svg>' for i,g in enumerate(TABS))
def crumbs(names): # top right, the last one is where we are
    out=''; x=1658
    for i,n in enumerate(reversed(names)):
        n=tr(n); w=max(150,len(n)*19+56); x0=x-w+ (12 if i else 0)
        if not i: out=f'<path d="M{x0+12} 44H1940V100H{x0}Z" fill="{K}" transform="translate(6 7)"/><path d="M{x0+12} 44H1940V100H{x0}Z" fill="{RED}" stroke="{K}" stroke-width="4"/>'+text(x0+34,82,n,29,WHITE)
        else: out=lean(x0,44,w,56,WHITE,6)+text(x0+w/2,82,n,27,K,MID)+out
        x=x0
    return out
def ground(): # as page::Header paints it on our own pages
    o=f'<rect width="{W}" height="{H}" fill="{BACK}"/>'
    for i,c in enumerate((TEAL,VIOLET,RED)): x=1990-i*120; o+=f'<path d="M{x} 0H{x+78}L{x-500} {H}H{x-578}Z" fill="{c}" opacity=".16"/>'
    return o
def bar():
    by=966; o=f'<rect y="{by}" width="{W}" height="{H-by}" fill="{K}"/>'+''.join(f'<rect y="{by+i*5}" width="{W}" height="5" fill="{c}"/>' for i,c in enumerate((TEAL,VIOLET)))
    o+=box(262,by+20,150,80,WHITE,0,10)+f'<g transform="translate(337 {by+60}) scale(-1 1)"><circle cx="-18" cy="-22" r="7" fill="{K}"/><path d="M-44-3L-34-13L-20-11L-10-1L0-2M-21-10L-28 7L-16 13L-19 27M-28 7L-34 17L-48 17" fill="none" stroke="{K}" stroke-width="7" stroke-linecap="round" stroke-linejoin="round"/><path fill="{RED}" d="M8-6H32V-19L58 0L32 19V6H8Z"/></g>'
    o+=text(604,by+68,tr('Days'),30,WHITE,'style="font-stretch:88%"')+coin(736,by+56,29)
    return o+box(1078,by+22,128,70,BLUE,0,10)+f'<g transform="translate(1078 {by+22})" fill="#fff"><path d="M14 44Q14 34 26 32L44 20Q52 16 66 16Q82 16 92 30L108 34Q116 36 115 47H106A11 11 0 0 0 84 47H48A11 11 0 0 0 26 47H15Z"/><circle cx="37" cy="48" r="7.5"/><circle cx="95" cy="48" r="7.5"/></g>'
coin=lambda x,y,r:f'<circle cx="{x}" cy="{y}" r="{r}" fill="{YELLOW}"/>' # the game writes the $ on it
def title(x,y,s,size,width,e=''): return ''.join(f'<path d="M{x-6+i*14} {y+size*.2+i*11}h{width}l-3 9h-{width}Z" fill="{c}"/>' for i,c in enumerate((TEAL,VIOLET)))+text(x,y,s,size,K,e)
def page(name,body): (OUT/f'{name}-{LANG}.html').write_text(f'<!doctype html><meta charset=utf-8><style>{CSS}</style><body><svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">{body}</svg>')

# --- My Home
def house(): # a flat drawing of a row of lock-ups in the evening sun, the last one half open
    g=860; o=f'<circle cx="1490" cy="270" r="170" fill="{YELLOW}"/>'+''.join(f'<rect x="1300" y="{y}" width="380" height="{h}" fill="{BACK}"/>' for y,h in((250,7),(280,11),(314,15),(350,20)))
    o+=f'<path d="M0 {g}V700Q120 620 260 690T560 660T900 700T1300 640T1640 690T1920 640V{g}Z" fill="#bfe6cf"/><rect y="{g}" width="{W}" height="120" fill="#d3dae8"/>'
    o+=f'<rect x="960" y="410" width="1000" height="{g-410}" fill="#fff" stroke="{K}" stroke-width="6"/><rect x="936" y="376" width="1030" height="38" fill="{VIOLET}" stroke="{K}" stroke-width="6"/>'
    o+=''.join(f'<path d="M{x} {y}h34M{x+46} {y}h20" stroke="#d3dae8" stroke-width="6"/>' for x,y in((985,440),(1180,466),(1226,436),(1410,462),(1452,436),(1640,466),(1672,620),(1668,770),(1898,450)))
    for k,(x,c) in enumerate(((1000,TEAL),(1230,RED),(1460,BLUE),(1690,YELLOW))):
        o+=f'<rect x="{x}" y="490" width="196" height="{g-490}" fill="{K if k==3 else c}" stroke="{K}" stroke-width="6"/>'+box(x+66,428,64,48,WHITE,0,8,5)+text(x+98,464,str(k+6),34,K,MID)
        if k==3: o+=f'<svg x="{x+14}" y="{g-112}" width="168" height="108" viewBox="0 0 100 60">{nose(WHITE,RED)}</svg><rect x="{x}" y="490" width="196" height="190" fill="{c}" stroke="{K}" stroke-width="6"/><path d="M{x} 528h196M{x} 566h196M{x} 604h196M{x} 642h196" stroke="{K}" stroke-width="4"/><rect x="{x+76}" y="652" width="44" height="14" rx="5" fill="{K}"/>'
    o+=''.join(f'<path d="M{x} {g}V{y}" stroke="{K}" stroke-width="9"/><ellipse cx="{x}" cy="{y-20}" rx="{r}" ry="{r*1.3}" fill="{c}" stroke="{K}" stroke-width="6"/>' for x,y,r,c in((84,600,92,'#7cc79b'),(200,740,60,'#9ad9b3')))
    return o
nose=lambda c,w:f'<path fill="{c}" d="M24 2H76L86 22L95 27Q98 30 98 36V56H84V50H16V56H2V36Q2 30 5 27L14 22Z"/><path fill="{w}" d="M28 7H72L79 21H21Z"/><circle cx="16" cy="33" r="5.5" fill="{w}"/><circle cx="84" cy="33" r="5.5" fill="{w}"/><path fill="{w}" d="M32 30H68V38H32Z"/>'
def garage(c=WHITE,w=BLUE): return f'<path fill="{c}" d="M6 14L50 2L94 14V98H83V26H17V98H6Z"/>'+''.join(f'<rect x="21" y="{30+i*9}" width="58" height="6" fill="{c}"/>' for i in range(4))+f'<g transform="translate(24 69) scale(.52)">{nose(c,w)}</g>'
gauge='<path d="M17 76A42 42 0 1 1 83 76" fill="none" stroke="#fff" stroke-width="11" stroke-linecap="round"/><path d="M44 54L74 30L56 62Z" fill="#ffc51f"/><circle cx="50" cy="58" r="9" fill="#fff"/>'
star='<path fill="#fff" d="M50 6L62.500 37L96 39L70 60L79 93L50 74L21 93L30 60L4 39L37.500 37Z"/>'
info='<circle cx="50" cy="50" r="42" fill="none" stroke="#fff" stroke-width="9"/><circle cx="50" cy="29" r="7" fill="#fff"/><path fill="#fff" d="M38 42H57V68H64V76H37V68H44V50H38Z"/>'
def home():
    o=ground()+house()+tabs(262,36,70,78,84)+crumbs(['The Lock-Up'])
    s=tr('The Lock-Up'); o+=title(262,300,s,136,1000 if LANG=='en' else 590)
    for i,(name,sub,g,c) in enumerate((('Garage','cars',garage(),BLUE),('Units','km/h  kg  hp' if LANG=='en' else 'km/h  kg  KM',gauge.replace('#fff',WHITE),BLUE),('Game Status','%',f'<path fill="#fff" d="{CUP}"/>',BLUE),('Achievements','47 to unlock',star,BLUE),('Licenser Credits','Trademarks',info,BLUE))):
        x0,x1=[240+2.8125*v for v in((5,101),(106,202),(208,304),(310,406),(411,507))[i]]; x,y,w,h=x0+3,480,x1-x0-14,428
        n=tr(name); o+=box(x,y,w,h,WHITE,8,14,6)+box(x+30,y+28,w-60,222,c,6,12,5)+f'<svg x="{x+w/2-80}" y="{y+59}" width="160" height="160" viewBox="0 0 100 100">{g}</svg>'
        o+=text(x+w/2,y+315,n,round(fit(n,35,w-30,.74),1),K,MID)+f'<path d="M{x+6} {y+350}h{w-12}v{h-370}q0 14-14 14h-{w-40}q-14 0-14-14Z" fill="{K}"/>'
        if sub=='cars': o+=text(394,y+397,tr(sub),30,WHITE)
        elif sub=='%': o+=text(1014,y+397,'%',30,WHITE)
        else: t=tr(sub); o+=text(x+w/2,y+397,t,round(fit(t,28,w-36,.68),1),WHITE,MID+' xml:space="preserve"')
    page('HomeHome',o+bar())
def garage_list():
    o=ground()+tabs(262,36,70,78,84)+crumbs(['The Lock-Up','Garage'])+box(262,146,150,160,BLUE,8,14,6)+f'<svg x="282" y="170" width="110" height="110" viewBox="0 0 100 100">{garage()}</svg>'+title(446,262,tr('Garage'),110,560)
    page('HomeGarage',o+box(330,372,1260,566,K,9,14)+bar())
def status():
    o=ground()+''.join(f'<rect x="{1240+i*76}" y="{-20+j*76}" width="76" height="76" fill="{K}" opacity="{.012+.005*i:.3f}"/>' for i in range(9) for j in range(12) if (i+j)%2==0)
    o+=box(262,36,150,164,BLUE,8,14,6)+f'<svg x="277" y="58" width="120" height="120" viewBox="0 0 100 100"><path fill="#fff" d="{CUP}"/></svg>'+title(446,160,tr('Game Status'),92,700)+crumbs(['The Lock-Up','Game Status']); dark=lambda x,y,w,h:f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="{K}"/>'
    o+=box(262,240,1396,98,WHITE,7)+text(296,301,tr('Complete'),35)+f'<rect x="556" y="267" width="768" height="44" rx="6" fill="{K}"/><rect x="562" y="273" width="756" height="32" fill="#3a4152"/>'+dark(1396,256,244,66)+text(1600,303,'%',36,WHITE)
    o+=box(262,354,1396,98,WHITE,7)+text(296,415,tr('Prize money total'),35)+dark(1000,370,640,66).replace('x="1000"','x="692"').replace('width="640"','width="948"')+coin(736,402,29)
    o+=box(262,468,880,478,WHITE,7)+box(1160,468,498,478,WHITE,7)
    for i,n in enumerate(('Total races','Total wins','Average win ratio','Average ranking','Cars owned','Value of cars owned')):
        y=508+i*78; o+=(f'<path d="M282 {y+39}H1122" stroke="#d3dae8" stroke-width="3"/>' if i<5 else '')+text(290,y+11,tr(n),31)+dark(690 if i==5 else 800,y-30,432 if i==5 else 322,60)
        if i==2: o+=text(1070,y+13,'%',34,WHITE)
        if i==5: o+=coin(734,y+1,25)
    for i,(a,b) in enumerate((('#ffc51f',0),('#dfe5ee',0),('#e39a62',0),(0,0))):
        x,y=1236,728+i*58
        if i<3: g=f'<path d="M-19-30H-3L5-8L-8-2ZM19-30H3L-5-8L8-2Z" fill="{RED}" stroke="{K}" stroke-width="3"/><circle cy="11" r="19" fill="{a}" stroke="{K}" stroke-width="3.500"/>'+text(0,20,str(i+1),24,K,MID)
        else: g=f'<path d="M-20-22L0-8L20-22V9L0 26L-20 9Z" fill="{YELLOW}" stroke="{K}" stroke-width="5" stroke-linejoin="round"/><path d="M20-22L0-8V26L20 9Z" fill="#2aa54b"/>'
        o+=f'<g transform="translate({x} {y}) scale(.84)">{g}</g>'+dark(1290,y-25,340,50)
    page('HomeStatus',o+bar())

# --- the Tuning Shop: the signs alone, the game lays them over its photographs
PLACES=[(int(a,16),int(b,16),[int(v) for v in c.split(',')]) for a,b,c in re.findall(r'\{(0x[0-9A-F]+), (0x[0-9A-F]+), (?:true|false), [^{]*\{([^}]*)\}\}',(SRC/'src/gt2formats/tuning_pages.h').read_text())]
NAMES={0x1FFD1:('intake','Intake'),0x1FFE0:('muffler','Exhaust'),0x1FFE1:('brakes','Brakes'),0x1FFE2:('engine','Engine'),0x1FFE3:('drivetrain','Drivetrain'),0x1FFE4:('turbo','Turbo'),0x1FFE5:('suspension','Suspension'),0x1FFE6:('tires','Tires'),0x1FFDF:('electronics','Electronics'),0x1FFE7:('others','Others')}
ROWS={0x70B:'Headers & Exhaust',0x6EB:'Brakes',0x6EC:'Brake Balance Controller',0x700:'Forged Internals',0x705:'Port & Polish',0x1FFDE:'Fuel',0x1FFD0:'Timing Kit',0x702:'NA Tune-up',0x701:'Displacement',0x1FFDD:'Ignition',0x1FFCF:'Water Pump',0x6F5:'Transmission',0x6EF:'Clutch',0x6FC:'For Professionals',0x6F4:'Flywheel',0x6FE:'Driveshaft',0x725:'Turbo Kits',0x723:'Intercooler',0x717:'Suspension Kits',0x715:'For Professionals',0x71F:'Sports Tires',0x71B:'Racing Slick Tires',0x71A:'Dirt Racing Tires',0x719:'For Professionals',0x711:'Weight Reduction',0x70D:'Racing Modification'}
def sign(s): return f'<g transform="rotate(-2 960 200)">'+lean(640,140,640,132,WHITE,10,6)+f'<path d="M1290 140l-26 132h-40l26-132Z" fill="{RED}"/><path d="M1246 140l-26 132h-22l26-132Z" fill="{BLUE}"/>'+lean(640,140,640,132,'none',0,6)+text(924,243,s,112,K,MID)+'</g>'
def tuning(i):
    pid=0x1FFFE if not i else 0x1FFE0+i-1; here=[p for p in PLACES if p[0]==pid and p[2][1]>200 and p[2][1]<960]; name=NAMES.get(pid)
    o=tabs(268,40,76,76,92)+crumbs(['Shop','Tune Up']+([name[1]] if name else []))+sign('Tuning')
    if not i:
        o+=lean(780,300,360,48,BLUE,5)+text(960,335,tr('Parts lineup'),30,WHITE,MID)
        for _,to,(x0,y0,x1,y1,r) in here:
            if to==0x1FFE8: o+=box(x0,y0,x1-x0,y1-y0,WHITE,7,r)+f'<g transform="translate({x0+24} {y0+6}) scale(.44)"><path fill="{K}" d="M86 24L72 38L62 36L60 26L74 12Q56 6 46 20Q41 29 45 40L16 78Q8 90 18 98Q28 105 37 94L62 55Q76 58 84 47Q91 36 86 24Z"/></g>'+text((x0+x1)/2+20,y0+40,tr('Service'),31,K,MID); continue
            ic,n=NAMES[to]; n=tr(n); o+=box(x0,y0,x1-x0,y1-y0,WHITE,9,r,6)+f'<svg x="{x0+20}" y="{y0+20}" width="{x1-x0-40}" height="{y1-y0-40}" viewBox="0 0 100 100" overflow="visible">{ICON[ic]}</svg>'
            o+=f'<g>{lean(x0-22,y1+14,x1-x0+44,44,K,0,2)}</g>'+text((x0+x1)/2,y1+46,n,round(fit(n,27,x1-x0+10,.66),1),WHITE,MID)
    else:
        ic,n=name; n=tr(n); w=max(330,len(n)*30+70)
        x=960-(150+w)/2; o+=lean(x+128,330,w,74,K,0,2)+text(x+172,384,n,46,WHITE)+lean(x+118,408,len(tr('Parts lineup'))*18+96,40,RED,0,3)+text(x+168,437,tr('Parts lineup'),24,WHITE)+box(x,310,140,148,WHITE,8,14,6)+f'<svg x="{x+20}" y="334" width="100" height="100" viewBox="0 0 100 100" overflow="visible">{ICON[ic]}</svg>'
        for _,to,(x0,y0,x1,y1,r) in here: o+=lean(x0,y0+5,x1-x0,y1-y0-14,WHITE,7,5)+f'<path d="M{x0+14} {y0+8}h26l-12 {y1-y0-20}h-26Z" fill="{BLUE}"/>'+text(x0+62,y0+49,tr(ROWS[to]),round(fit(tr(ROWS[to]),35,x1-x0-90,.68),1))
    page(f'Signs{i}',o+bar())
for LANG in('en','pl'):
    home(),garage_list(),status()
    for i in range(9): tuning(i)
