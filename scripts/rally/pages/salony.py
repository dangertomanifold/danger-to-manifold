# Our drawn pieces of the dealers, the makers' race lists, the special models and the car in the garage (src/gt2formats/disc_pages.inc), in the
# rally-sticker style. No picture of the disc is in them. In English and in Polish, each on a clear page of 1920 x 1080.
#   salony.py <folder with archivo-*-standard-*.woff2> <source tree> <strony.py> <out folder>
import json,re,sys
from pathlib import Path
ARC,SRC,BASE,OUT=sys.argv[1:5]; OUT=Path(OUT); OUT.mkdir(exist_ok=True,parents=True); HERE=Path(__file__).parent
sys.argv=['strony.py',ARC,SRC,str(OUT)]; g={'__name__':'strony'}; exec(Path(BASE).read_text().split('# --- My Home')[0],g); globals().update({k:v for k,v in g.items() if k!='__name__'})
f={}; exec((HERE/'flagi.py').read_text(),f); FLAG,LAND=f['FLAG'],f['LAND']
TEXT={}
for l in('en','pl'): q={}; exec((HERE/f'texts_{l}.py').read_text(),q); TEXT[l]=q['P']
BOX=json.loads((HERE/'boxes.json').read_text())
CSS+=CSS.split('\n')[0].replace('font-style:italic','font-style:normal').replace('standard-italic','standard-normal')
PL.update({'New':'Nowe','Line up':'Modele','Used':'Używane','Special':'Specjalne','Event':'Zawody','Special Model':'Model specjalny','Information':'Dane','Race Event':'Zawody','Buy':'Kup','Sell':'Sprzedaj','Get in':'Wsiadaj','Car Setup':'Ustawienia','Value':'Cena','Change':'Zmień','color':'kolor','Scanner OBD':'Skaner OBD'})
MAKERS='Alfa Romeo;Audi;Citroën;Daihatsu;Dodge;Ford;Honda;Jaguar;Lancia;Lotus;Mazda;MINI and MG;Mitsubishi;Nissan;Opel;Peugeot;Plymouth;Renault;Shelby;Subaru;Suzuki;Toyota;TVR;Tommykaira;Vector;Venturi;Volkswagen'.split(';')
key=lambda b:re.sub('[^a-z]','',b.lower())
names=[]
def out(name,body,extra=''):
    (OUT/f'{name}.html').write_text(f'<!doctype html><meta charset=utf-8><style>{CSS}</style><body>'+(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">{body}</svg>' if body else '')+extra); names.append(name)
def coin(x,y,r,b=0): return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{YELLOW}"/>'+text(x,y+r*.52,'$',r*1.5,K,MID)
g['coin']=coin # here the piece has its $ itself
# what the signs show, each a white drawing of 120 x 62 on its colour
WIN='fill="#fff"'
HOLES=lambda c,a,b,y=48:f'<circle cx="{a}" cy="{y}" r="11.500" fill="{c}"/><circle cx="{b}" cy="{y}" r="11.500" fill="{c}"/><circle cx="{a}" cy="{y}" r="8" {WIN}/><circle cx="{b}" cy="{y}" r="8" {WIN}/>'
def new(c): return f'<path {WIN} d="M3 46Q1 37 9 35L31 30Q43 17 57 15H74Q86 16 96 29L110 31Q117 33 117 46Q117 49 113 49H7Q3 49 3 46Z"/><path fill="{c}" d="M40 30Q48 21 58 20V30ZM62 20H73Q82 21 89 30H62Z"/>'+HOLES(c,29,92)
def old(c): return f'<path {WIN} d="M3 47V36Q4 33 9 32L31 29L41 16Q43 13 48 13H80Q84 13 87 17L96 29L111 31Q117 32 117 37V47L114 49H6Z"/><path fill="{c}" d="M38 29L46 18H59V29ZM63 18H79L88 29H63Z"/>'+HOLES(c,28,91)
def spec(c): return f'<path {WIN} d="M1 49V43Q6 36 24 32L34 29Q46 17 60 16H74Q84 17 92 27L103 30V17H94V10H120V17H111V31Q118 36 118 49Z"/><path fill="{c}" d="M42 29Q50 21 60 20H63V29ZM67 20H74Q81 21 86 29H67Z"/><path fill="{c}" d="M52 34H76V46H52Z"/>'+f'<text x="64" y="44.500" font-size="12" fill="#fff" text-anchor="middle">1</text>'+HOLES(c,28,93)
def event(c): return f'<g transform="translate(29 0) scale(.62)"><path {WIN} d="{CUP}"/></g>'+''.join(f'<rect x="{x+i*7}" y="{14+j*7}" width="7" height="7" {WIN}/>' for x in(0,92) for i in range(4) for j in range(4) if (i+j)%2==0)
def sign(word,art,c): # 240 x 156 is the place of a sign, its frame when chosen
    x,y,w,h=843,465,234,150; word=tr(word)
    o=box(x,y,w,h,WHITE,8,14,6)+f'<path d="M{x+6} {y+20}q0-14 14-14h{w-40}q14 0 14 14V{y+98}H{x+6}Z" fill="{c}"/><path d="M{x+6} {y+98}h{w-12}v5h-{w-12}Z" fill="{K}"/>'
    o+=f'<svg x="{x+44}" y="{y+12}" width="{w-88}" height="84" viewBox="0 4 120 60">{art(c)}</svg>'
    return o+text(x+w/2,y+136,word,round(fit(word,33,w-26,.72),1),K,MID)
SIGNS=dict(new=('New',new,BLUE),lineup=('Line up',new,BLUE),used=('Used',old,TEAL),special=('Special',spec,VIOLET),event=('Event',event,RED))
def button(cx,cy,w,h,word,c,ink,size): word=tr(word); return box(round(cx-w/2),round(cy-h/2),w,h,c,7,14,6)+text(cx,cy+size*.36,word,round(fit(word,size,w-22,.7),1),ink,MID)
def info(x,y): return box(x-50,y-50,100,100,BLUE,6,14,5)+f'<svg x="{x-38}" y="{y-38}" width="76" height="76" viewBox="0 0 100 100"><circle cx="50" cy="50" r="42" fill="none" stroke="#fff" stroke-width="9"/><circle cx="50" cy="29" r="7" fill="#fff"/><path fill="#fff" d="M38 42H57V68H64V76H37V68H44V50H38Z"/></svg>'
def cockpit(x,y): # the car's first model in its room: a car under a cross
    return box(x-50,y-50,100,100,BLUE,6,14,5)+f'<path d="M{x-44} {y-18}H{x+44}M{x+20} {y-44}V{y+44}" stroke="{YELLOW}" stroke-width="4"/><svg x="{x-42}" y="{y-20}" width="84" height="44" viewBox="0 8 120 56">{new(BLUE)}</svg>'
def arrow(d): return lean(906,512,108,54,YELLOW,6,4,.2*d)+f'<path transform="translate(960 539) scale({d} 1)" d="M-34-6H6V-18L36 0L6 18V6H-34Z" fill="{K}"/>'
def dots(x,ys): return ''.join(f'<circle cx="{x}" cy="{y}" r="14" fill="{YELLOW}"/>' for y in ys)
def stage(): # a light head as on our other pages over the black floor, where the disc's car stands
    o=f'<defs><clipPath id="h"><rect width="{W}" height="132"/></clipPath><clipPath id="s"><path d="M0 142H214V966H0ZM1706 142H{W}V966H1706Z"/></clipPath></defs><rect width="{W}" height="132" fill="{BACK}"/>'
    o+='<g clip-path="url(#h)">'+''.join(f'<rect x="{i*33}" y="{j*33}" width="33" height="33" fill="{K}" opacity="{max(0,.2-i*.012):.3f}"/>' for i in range(17) for j in range(4) if (i+j)%2)+''.join(f'<path d="M{x} 0h46l-58 132h-46Z" fill="{c}"/>' for x,c in((700,TEAL),(762,VIOLET),(824,RED)))+'</g>'
    o+=''.join(f'<rect y="{132+i*5}" width="{W}" height="5" fill="{c}"/>' for i,c in enumerate((TEAL,VIOLET)))
    return o+'<g clip-path="url(#s)">'+''.join(f'<path d="M{x} 142h40l-262 824h-40Z" fill="{c}" opacity=".5"/>' for b in(40,1970) for x,c in((b,TEAL),(b+54,VIOLET),(b+108,RED)))+'</g>'
WR='M86 24L72 38L62 36L60 26L74 12Q56 6 46 20Q41 29 45 40L16 78Q8 90 18 98Q28 105 37 94L62 55Q76 58 84 47Q91 36 86 24Z'
def story(n):
    b=BOX[str(n)]; x0,x1=240+2.8125*b[0]-20,240+2.8125*b[2]+20; y0=2.25*b[1]-14; y1=2.25*b[3]+12; low=LOW[n]
    y1=min(max(y1,y0+118),low-16); t=TEXT[LANG][n].replace('&','&amp;')
    return f'''<div style="position:absolute;box-sizing:border-box;left:{x0:.0f}px;top:{y0:.0f}px;width:{x1-x0:.0f}px;border:5px solid {K};border-radius:12px;background:#fff;box-shadow:7px 7px 0 {K};padding:9px 16px 10px;overflow:hidden" id="b"><div style="position:absolute;left:0;right:0;bottom:0;height:0"></div><div id="t" lang="{LANG}" style="font-family:Arc;font-weight:640;font-stretch:84%;line-height:1.2;color:{K};hyphens:auto"><svg id="f" viewBox="0 0 60 40" style="float:left;border:3px solid {K};border-radius:4px">{FLAG[LAND[n]]}</svg>{t}</div></div>
<script>function go(){{let z=33;const M={y1-y0:.0f};do{{z-=.5;t.style.fontSize=z+'px';f.style.height=z*1.75+'px';f.style.width=z*2.62+'px';f.style.margin=`${{z*.18}}px ${{z*.5}}px ${{z*.1}}px 0`}}while(b.offsetHeight>M&&z>15);return z}}</script>'''
rows=(Path(SRC)/'src/gt2formats/disc_pages.inc').read_text(); rows=re.sub(r'\n\)",\nR"\(','\n',rows[rows.index('kList[] = {'):]); LOW={}; at=0
for l in rows.split('\n'):
    l=l.replace('R"(',''); w=l.split()
    if l.startswith('page '): at=int(w[1])
    if l.startswith('lay sign-'): LOW[at]=min(LOW.get(at,999),int(w[3])-75)
for LANG in('en','pl'):
    g['LANG']=LANG; p='pl-' if LANG=='pl' else ''
    out(p+'bar',bar())
    for k,(w,a,c) in SIGNS.items(): out(p+'sign-'+k,sign(w,a,c))
    for b in MAKERS: out(f'{p}where-{key(b)}',crumbs([b,'Special Model','Information']))
    out(p+'buy',button(1474,816,164,132,'Buy',RED,WHITE,52))
    change=box(1384,620,184,88,BLUE,6,14,5)+text(1476,658,tr('Change'),27,WHITE,MID)+text(1476,690,tr('color'),27,WHITE,MID)
    out(p+'special',stage()+tabs(262,26,70,78,84)+dots(504,[644,707,770])+coin(384,852,40)+change+bar())
    v=tr('Value'); setup=box(1222,652,352,62,WHITE,7,12,5)+f'<path transform="translate(1242 663) scale(.4)" fill="{K}" d="{WR}"/>'+text(1418,694,tr('Car Setup'),32,K,MID)
    out(p+'garage',stage()+tabs(262,26,70,78,84)+crumbs(['The Lock-Up','Garage']).replace('<svg','<svg')+text(443,716,v,round(fit(v,44,165,.7),1),WHITE)+text(620,712,':',44,WHITE)+dots(502,[766,831,891])+button(1300,826,168,120,'Sell',WHITE,K,36)+button(1490,826,168,120,'Get in',BLUE,WHITE,36)+info(1131,853)+cockpit(983,853)+setup+bar())
    s=tr('Scanner OBD') if LANG=='pl' else 'OBD scanner'
    out(p+'scan',box(600,500,279,57,BLUE,6,12,5)+f'<path transform="translate(616 512)" fill="#fff" fill-rule="evenodd" d="M0 0H50L43 32H7ZM8 7V12H13V7ZM17 7V12H22V7ZM26 7V12H31V7ZM35 7V12H40V7ZM11 18V23H16V18ZM21 18V23H26V18ZM31 18V23H36V18Z"/>'+text(770,539,s,round(fit(s,28,196,.66),1),WHITE,MID))
    if LANG=='en':
        out('tabs',tabs(262,26,70,78,84)); out('arrow-left',arrow(-1)); out('arrow-right',arrow(1)); out('info',info(960,540)); out('cockpit',cockpit(960,540))
    for b in 'Daihatsu;Honda;Mazda;Mitsubishi;Nissan;Subaru;Suzuki;Toyota;Lotus;MINI and MG;Volkswagen;Dodge;Ford'.split(';'): out(f'{p}race-{key(b)}',crumbs([b,'Race Event']))
    for n in TEXT[LANG]: out(f'{p}story-{n}','',story(n))
(OUT/'names.json').write_text(json.dumps(names)); print(len(names))
