# String literals of C++ sources, with adjacent literals joined: (file, line, text)
import re,sys
TOK=re.compile(r'//[^\n]*|/\*.*?\*/|\'(?:\\.|[^\'\\\n])*\'|(?:u8)?R"(\w*)\((.*?)\)\1"|(?:u8|u|L)?"((?:\\.|[^"\\\n])*)"|\n|[^\s"\'/]+|/|\s',re.S)
ESC={'n':'\n','t':'\t','"':'"','\\':'\\',"'":"'",'r':'\r','0':'\0'}
def un(s):
    b=bytearray();i=0
    while i<len(s):
        if s[i]=='\\':
            c=s[i+1]
            if c=='x':
                m=re.match(r'[0-9a-fA-F]+',s[i+2:]); b.append(int(m[0],16)&255); i+=2+len(m[0]); continue
            if c in '01234567':
                m=re.match(r'[0-7]{1,3}',s[i+1:]); b.append(int(m[0],8)&255); i+=1+len(m[0]); continue
            if c=='u': b+=chr(int(s[i+2:i+6],16)).encode(); i+=6; continue
            b+=ESC.get(c,c).encode(); i+=2
        else: b+=s[i].encode(); i+=1
    return b.decode('utf8','replace')
def literals(path):
    src=open(path,encoding='utf8',errors='replace').read()
    line=1; cur=None; out=[]; pre=''
    for m in TOK.finditer(src):
        t=m[0]
        if m[3] is not None or m[2] is not None:
            s=un(m[3]) if m[3] is not None else m[2]
            if cur: cur[1]+=s
            else: cur=[line,s,pre]
        elif t.strip()=='' or t.startswith('//') or t.startswith('/*'): pass
        else:
            if cur: out.append((path,cur[0],cur[1],cur[2])); cur=None
            pre=t
        line+=t.count('\n')
    if cur: out.append((path,cur[0],cur[1],cur[2]))
    return out
