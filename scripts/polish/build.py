#!/usr/bin/env python3
"""texts/polish.txt -> src/gt2formats/polish_texts.inc, and what is missing.

python3 scripts/polish/build.py            writes the table; prints how many texts of the code have no Polish yet
python3 scripts/polish/build.py --list     lists them, file by file, and the lines of polish.txt the code no longer uses
python3 scripts/polish/build.py --wide     short labels whose Polish is much longer than the English
"""
import glob, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lit import literals
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEXTS, TABLE = ROOT + '/texts/polish.txt', ROOT + '/src/gt2formats/polish_texts.inc'
SKIP = re.compile(r'check|_xr|android|_web|translate|polish|_recordings|_picture')
# Letters the game can draw.
LETTERS = set('ąćęłńóśźżĄĆĘŁŃÓŚŹŻ°')

def read():
    pairs, bad, key = {}, [], None
    for n, line in enumerate(open(TEXTS, encoding='utf8'), 1):
        line = line.rstrip('\n')
        if not line.strip(): key = None; continue
        if line.startswith('== ') or (line.startswith('# ') and key is None and not pairs): key = None; continue
        if line.startswith('  '):
            if key is None: bad.append(f'{n}: Polish without an English line'); continue
            said = line[2:]
            if key in pairs and pairs[key] != said: bad.append(f'{n}: two different texts for: {key}')
            figures = re.sub(r'\[[^\]]*\]', '', said)
            for c in '#*':
                if figures.count(c) > key.count(c): bad.append(f'{n}: more {c} than in English: {key}')
            for c in said:
                if ord(c) > 126 and c not in LETTERS: bad.append(f'{n}: no letter {c!r} in the fonts: {said}')
            if any(k.count('|') != 2 for k in re.findall(r'\[([^\]]*\|[^\]]*)\]', said)): bad.append(f'{n}: a plural needs three forms: {said}')
            for button in re.findall(r'\{\w+\}', key):
                if key.count(button) != said.count(button): bad.append(f'{n}: lost button {button}: {key}')
            pairs[key] = said; key = None
        else: key = line
    return pairs, bad

def norm(t):
    t = t.replace('%%', '\0')
    t = re.sub(r'%[-+0]*(?:\d+|\*)?(?:\.\d+)?(?:l|ll|z)?[diufgx]', '#', t)
    return re.sub(r'%[-\d.*]*s', '*', t).replace('\0', '%')

def used():
    found = {}
    files = glob.glob(ROOT + '/tools/gt2game/*') + glob.glob(ROOT + '/src/gt2formats/*') + glob.glob(ROOT + '/src/game/**/*', recursive=True)
    for path in sorted(files):
        if not re.search(r'\.(h|cpp|inl)$', path) or SKIP.search(os.path.basename(path)): continue
        for _, _, text, before in literals(path):
            if not re.search('[A-Za-z]{2}', text) or 'include' in before: continue
            if ' ' not in text and not re.match('[A-Z]', text): continue
            if '\n' in text and len(text) < 400: continue  # the log
            found.setdefault(norm(text), path[len(ROOT) + 1:])
    return found

def quoted(t): return '"' + t.replace('\\', '\\\\').replace('"', '\\"') + '"'

pairs, bad = read()
for b in bad: print('polish.txt', b)
with open(TABLE, 'w', encoding='utf8') as out:
    out.write('// Made by scripts/polish/build.py of texts/polish.txt. Do not edit.\n')
    for e, p in pairs.items(): out.write('{%s, %s},\n' % (quoted(e), quoted(p)))

code = used()
low = {k.lower() for k in pairs}
pieces = '\n'.join(pairs).lower()
def known(t):
    if t.strip().lower() in low or t.lower() in low: return True
    # A piece the code puts together with others (" points lost") has to stand in a longer line; a label by itself does not count.
    piece = t != t.strip() or t.endswith((':', '$', '(')) or t.startswith((',', '.', ')', ';'))
    words = [w.strip() for w in re.split(r'\{\w+\}|  +', t) if re.search('[A-Za-z]{2}', w)]
    if words and all(w.lower() in low or (piece and w.lower() in pieces) for w in words): return True
    return all(s.lower() in low for s in re.split(r'(?<=[.?!]) ', t.strip()))
missing = [(f, t) for t, f in code.items() if not known(t)]
everything = '\n'.join(code).lower()
unused = [e for e in pairs if e not in code and not all(p.strip().lower() in everything for p in re.split(r'[#*$]+', e) if re.search('[A-Za-z]{2}', p))]
print(len(pairs), 'Polish texts,', len(missing), 'texts of the code without one,', len(unused), 'lines the code may no longer use')
if '--list' in sys.argv:
    last = ''
    for f, t in missing:
        if f != last: print('==', f); last = f
        print(t.replace('\n', '\\n'))
    print('== no longer in the code?'); print('\n'.join(unused))
if '--wide' in sys.argv:
    for e, p in pairs.items():
        if len(e) <= 28 and len(p) > max(len(e) * 1.35, len(e) + 5): print(f'{len(p) - len(e):+d}  {e}  |  {p}')
sys.exit(bool(bad))
