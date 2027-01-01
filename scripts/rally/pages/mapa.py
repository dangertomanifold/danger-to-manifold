# mapa.py <folder z krojem Archivo (files/archivo-*-standard-italic.woff2)> <make_map.py z kod-v217> <logo.svg> <out>: glowna mapa w stylu "Naklejki rajdowe", 2560 x 1440.
# Pisze <out>/{en,pl}{,2}.html (2 = z drugimi dzielnicami), {en,pl}-two.html (znak "2 graczy", przezroczyste tlo) i places.json, places2.json.
import sys,json
from pathlib import Path
ARC,SRC,LOGO,OUT=sys.argv[1:5]; OUT=Path(OUT); OUT.mkdir(exist_ok=True)
g={}; sys.argv=['x',str(Path(SRC).with_name('Anton.woff2')),str(Path(SRC).with_name('logo.png')),str(OUT/'old')]; exec(Path(SRC).read_text(),g)
SIGNS,ART,LOGO=g['SIGNS'],g['ART'],Path(LOGO).read_text()
NAMES={'en':dict(dyno='Dyno',north='North City',wheel='Wheel Shop',body='Body Shop',east='East City',west='West City',race='Go Race',home='The Lock-Up',license='Racing Licence',garage="Adrian's Garage",used='Used Cars',circuits='Circuits',tuning='Tuning',south='South City',workshop='Workshop',test='Quarter Mile',save='Save',load='Load',menu='Game Menu',two='2 Players'),
 'pl':dict(dyno='Hamownia',north='Północ',wheel='Felgi',body='Lakiernia',east='Wschód',west='Zachód',race='Wyścigi',home='Dziupla',license='Licencja',garage='Garaż Adriana',used='Giełda',circuits='Tory',tuning='Tuning',south='Południe',workshop='Warsztat',test='Kreska',save='Zapisz',load='Wczytaj',menu='Menu gry',two='2 graczy')}
SUB={'en':'Car Enthusiast Game. Unofficial fan mod','pl':'Gra dla zajaranych autami. Nieoficjalny mod'}
KIND={'home':'key','license':'key','circuits':'key','race':'race','north':'city','east':'city','west':'city','south':'city'}
SIGN=dict(std=('#1459e6','#ffffff'),key=('#ec2a30','#ffffff'),race=('#ffffff','#11141c'),city=('#5b35c9','#ffffff'))
SCENE={'fill="#000"/>':'fill="#eef1f6"/>','#a86c08':'#b9c4d6','#c98508':'#8ea3c6','#b27409':'#1459e6','#3b495b':'#12b5b0','#1b2030':'#dde3ec','stroke="#000"':'stroke="#eef1f6"','#85868a':'#5b35c9','fill="#000"':'fill="#eef1f6"'}
MOVE={'save':-62,'load':-20,'menu':16} # room for the wider letters
K='#050505'; AM='#f39c00'
fig=lambda x:f'<g fill="{K}"><circle cx="{x}" cy="34" r="12"/><path d="M{x-17} 78V62Q{x-17} 50 {x-5} 50H{x+5}Q{x+17} 50 {x+17} 62V78Z"/></g>'
ART['two_players']=(AM,fig(29)+fig(71)+f'<path fill="{K}" d="M22 90H78Q92 90 94 108L95 122Q95 133 86 131Q80 129 74 118H26Q20 129 14 131Q5 133 5 122L6 108Q8 90 22 90Z"/><path d="M26 97V111M18 104H34" stroke="{AM}" stroke-width="4.5"/><circle cx="69" cy="108" r="4.2" fill="{AM}"/><circle cx="79" cy="100" r="4.2" fill="{AM}"/>')
CSS=f'''@font-face{{font-family:Arc;font-weight:100 900;font-stretch:62% 125%;font-style:italic;unicode-range:U+0000-00FF,U+2000-206F;src:url(file://{ARC}/archivo-latin-standard-italic.woff2)}}@font-face{{font-family:Arc;font-weight:100 900;font-stretch:62% 125%;font-style:italic;unicode-range:U+0100-02BA;src:url(file://{ARC}/archivo-latin-ext-standard-italic.woff2)}}
*{{box-sizing:border-box;margin:0}}body{{width:1920px;height:1080px;overflow:hidden;position:relative;font-family:Arc;font-style:italic;font-stretch:112%;font-weight:800;color:#11141c}}body>*{{position:absolute}}.city{{inset:0;width:1920px;height:1080px}}
.frame{{left:262px;top:42px;width:1396px;height:870px;border:8px solid #11141c;outline:400px solid #11141c;outline-offset:-4px}}.sign{{background:var(--bg);border:5px solid #11141c;border-radius:10px;overflow:hidden;box-shadow:6px 6px 0 #11141c}}.sign svg{{width:100%;height:100%;display:block}}.sign.on{{outline:8px solid #ffc51f;box-shadow:13px 13px 0 #11141c}}
.lb{{width:340px;text-align:center;white-space:nowrap;font-size:31px;font-weight:900;line-height:1.3;paint-order:stroke;-webkit-text-stroke:9px #fff}}.lb.long{{font-size:28px;font-stretch:88%;line-height:1.44}}.lb.big{{font-size:44px;line-height:1.2}}.foot{{left:0;right:0;top:930px;text-align:center}}.logo svg{{height:62px}}.sub{{font-size:22px;color:#c9d0db}}'''
def sign(n,ico,px,py,ss):
    base,art=ART[ico]; k=KIND.get(n,'std'); bg,fg=SIGN[k]
    art=art.replace(base,'@B').replace('#fff','@B' if n!='circuits' else '@W').replace('#050505',fg).replace('@B',bg).replace('@W','#1a0305'); w,h=100*ss,145*ss*.8
    return f'<div class="sign {"on" if n=="home" else ""}" style="left:{px-w/2:.0f}px;top:{py-h/2:.0f}px;width:{w:.0f}px;height:{h:.0f}px;--bg:{bg}"><svg viewBox="0 0 100 145" preserveAspectRatio="none">{art}</svg></div>'
box=lambda px,py,ss:(px-50*ss,py-58*ss,px+50*ss,py+58*ss)
SHIFT={('en','circuits'):-10,('en','garage'):6,('en','license'):-4}
def label(n,x,low,lang,dx=0):
    dx+=SHIFT.get((lang,n),0)
    return f'<div class="lb {"big" if n in("home","race") else "long" if lang=="en" and n in("license","garage") else ""}" style="left:{x+dx-170:.0f}px;top:{low+4:.0f}px">{NAMES[lang][n]}</div>'
def page(lang,pairs):
    sc=g['scene'](); out=[]; place={}
    for a,b in SCENE.items(): sc=sc.replace(a,b)
    for n,icon,_,x,y,s in SIGNS:
        x+=MOVE.get(n,0); two=pairs and n in g['PAIR']
        if two: a,b=(x-36,y,s),(x+49,y+58*(s-.7),.7); out+=[sign(n,'city',*a),sign(n,'two',*b)]; place[n],place[n+'2']=box(*a),box(*b)
        else: out.append(sign(n,icon,x,y,s)); place[n]=box(x,y,s)
        out.append(label(n,x,y+58*s,lang,4 if two else 0))
    ex,ey=1572,846; place['exit']=(ex-62,ey-40,ex+62,ey+40)
    out.append(f'<div class="sign" style="left:{ex-62}px;top:{ey-40}px;width:124px;height:80px;--bg:#fff"><svg viewBox="-62 -40 124 80"><circle cx="-20" cy="-22" r="7" fill="#11141c"/><path d="M-46-3L-36-13L-23-11L-13-1L-4-2M-24-10L-30 7L-18 13L-21 27M-30 7L-36 17L-50 17" fill="none" stroke="#11141c" stroke-width="7" stroke-linecap="round" stroke-linejoin="round"/><path fill="#ec2a30" d="M6-6H28V-19L54 0L28 19V6H6Z"/></svg></div>')
    return f'<svg class="city" viewBox="0 0 1920 1080">{sc}</svg><div class="frame"></div>'+''.join(out)+f'<div class="foot"><div class="logo">{LOGO}</div><div class="sub">{SUB[lang]}</div></div>',place
put=lambda f,body,bg:(OUT/f).write_text(f'<!doctype html><meta charset=utf-8><style>{CSS}body{{background:{bg}}}</style><body>{body}')
frame=lambda b:[round((b[0]-240)/2.8125),round(b[1]/2.25),round((b[2]-240)/2.8125),round(b[3]/2.25)]
for lang in NAMES:
    for pairs in (False,True):
        body,place=page(lang,pairs); put(f'{lang}{"2" if pairs else ""}.html',body,'#11141c')
        two=(800,606,.92); place['two players']=box(*two); (OUT/f'places{"2" if pairs else ""}.json').write_text(json.dumps({n:frame(b) for n,b in place.items()}))
    put(f'{lang}-two.html',sign('two','two_players',*two)+label('two',two[0],two[1]+58*two[2],lang),'transparent')
