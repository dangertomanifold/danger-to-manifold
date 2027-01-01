# merge.py <new.inc> <polish_pictures.inc>: the pictures of the first replace theirs in the second
import re,sys
n=open(sys.argv[1]).read(); p=sys.argv[2]; s=open(p).read()
arr=lambda t:dict(re.findall(r'constexpr uint64_t (kPl\w+)\[\] = \{(.*?)\};',t,re.S)); tab=lambda t:re.findall(r'\{(k\w+)Png, (kPl\w+), (\d+), (\d+), (\d+)\}',t)
A,B=arr(s),arr(n); new={r[0] for r in tab(n)}; items=[(r,A[r[1]]) for r in tab(s) if r[0] not in new]+[(r,B[r[1]]) for r in tab(n)]
items.sort(key=lambda q:q[0][0]); head=s[:s.index('\n')+1]; mid=re.search(r'\nstruct PolishPart.*?kPolishParts\[\] = \{\n',s,re.S).group(0)
open(p,'w').write(head+'\n'.join('constexpr uint64_t kPl%d[] = {%s};'%(k,d) for k,(r,d) in enumerate(items))+mid+',\n'.join('{%sPng, kPl%d, %s, %s, %s}'%(r[0],k,r[2],r[3],r[4]) for k,(r,d) in enumerate(items))+'};\n'); print(len(items))
