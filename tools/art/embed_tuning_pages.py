# Packs the photographs (photo.py) and the signs (make_tuning_pages.py) into the game's source: <ph folder> <signs folder> <src/gt2formats>
import io,json,struct,sys
from pathlib import Path
from PIL import Image
import imagequant
PH,O,DST=map(Path,sys.argv[1:4]); inc='// PNG files as little-endian 64-bit words, written by embed_tuning_pages.py.\n'; total=0
def words(name,d):
    global inc,total
    n=len(d); total+=n; d+=b'\0'*(-n%8); w=struct.unpack(f'<{len(d)//8}Q',d)
    inc+=f'constexpr size_t k{name}Bytes = {n};\nconstexpr uint64_t k{name}Png[] = {{\n'+'\n'.join(','.join(f'0x{x:X}' for x in w[i:i+10])+',' for i in range(0,len(w),10))+'\n};\n'
pages=json.loads((O/'pages.json').read_text()); rows=''
for i,p in enumerate(pages):
    f=io.BytesIO(); Image.open(PH/f'{i}.png').convert('L').save(f,'PNG',optimize=True); words(f'Photo{i}',f.getvalue())
    q=imagequant.quantize_pil_image(Image.open(O/f'{i}.png').convert('RGBA'),dithering_level=.4,max_colors=256); f=io.BytesIO(); q.save(f,'PNG',optimize=True); words(f'Signs{i}',f.getvalue()); q.convert('RGBA').save(O/f'{i}-packed.png')
    for k,v in p['places'].items():
        t={'map':0,'home':0x398,'race':0x33F,'trophy':0x396,'exit':0 if not i else 0x1FFFE}.get(k); t=int(k) if t is None else t
        rows+=f'    {{0x{p["page"]:X}, 0x{t:X}, {str(k=="exit").lower()}, {", ".join(map(str,v["item"]))}, {{{", ".join(map(str,v["box"]))}}}}},\n'
(DST/'tuning_pages.inc').write_text(inc)
(DST/'tuning_pages.h').write_text('''#pragma once
// The Tuning Shop's page and its eight departments in the style of town_maps.h: written by make_tuning_pages.py and
// embed_tuning_pages.py (own drawing after the disc's pages, over the disc's photographs enlarged). GT2_OLD_TUNING=1 brings back the plain pages.
#include <cstdint>
#include <vector>
namespace gt2::tuning_page {
inline constexpr int kWidth = 1920, kHeight = 1080;
inline constexpr int kFirstPicture = 11, kPages = 9; // city_map::Picture: 11 the shop, 12 .. 19 its departments, + 100 * (n + 1) with place n lit
inline constexpr int kBarDrop = 27;                  // the bar's texts stand lower than on the disc's pages
struct Box { int16_t x0, y0, x1, y1, radius; };      // what lights up, in the picture's pixels; radius 0 = a line of text
struct Place { uint32_t page, target; bool exit; int16_t x0, y0, x1, y1; Box box; }; // the item's place in menu pixels
inline constexpr Place kPlaces[] = {
'''+rows+'''};
// A department's photograph alone (0 muffler .. 7 others), for the parts' lists; 0xAABBGGRR, kept until another is asked for.
inline constexpr int kIntercoolers = 8; // no department of the shop: the drawing behind the list of intercoolers
const std::vector<uint32_t>& Photograph(int department, int width, int height);
} // namespace gt2::tuning_page
'''); print('bytes',total)
