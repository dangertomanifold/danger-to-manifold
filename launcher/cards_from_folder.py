# Takes the pictures of the "Did you know" cards for the installer: python3 cards_from_folder.py <did-you-know folder> <this folder>
import sys,json,glob,os
from PIL import Image,ImageChops
src,out=sys.argv[1:3]
for p in glob.glob(out+'/ui/assets/tip*.png'): os.remove(p)
for tail in ('','-pl'): # the Polish set has the same cards in the same order
    L=[]
    for n,k in enumerate(x for x in json.load(open(src+f'/cards{tail}.json')) if x['public']):
        c=Image.open(f"{src}/{k['image']}").convert('RGB'); w,h=c.size; s=w/960
        # the panel behind the picture is a plain gradient from top to bottom: whatever differs from it is the picture
        bg=c.crop((int(402*s),0,int(402*s)+1,h)).resize((w,h)); d=ImageChops.difference(c,bg).convert('L').point(lambda v:min(255,v*40) if v>3 else 0)
        box=(int(410*s),int(20*s),int(946*s),int(446*s)); b=d.crop(box).getbbox(); b=(b[0]+box[0],b[1]+box[1],b[2]+box[0],b[3]+box[1])
        if b[0]<=box[0]+1: print('touches the edge:',k['id'])
        q=c.crop(b).convert('RGBA'); q.putalpha(d.crop(b))
        q.thumbnail((930,582)); W,H=620*3//2,388*3//2; o=Image.new('RGBA',(W,H),(14,18,28,0)); o.paste(q,((W-q.width)//2,(H-q.height)//2))
        o.quantize(160,method=Image.Quantize.FASTOCTREE).save(f'{out}/ui/assets/tip{n+1}{tail}.png',optimize=True); L.append({'Title':k['title'],'Text':k['text'],'Pic':f'tip{n+1}{tail}.png'})
    json.dump(L,open(out+f'/app/cards{tail}.json','w'),indent=1,ensure_ascii=not tail); print(len(L),'cards'+tail)
