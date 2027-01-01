# embed_part_art.py <folder of the pictures> <engine_extra_art.h>: the pictures of the parts that come with the program itself
import io,struct,sys,imagequant
from pathlib import Path
from PIL import Image
N=('conefilter','throttlebody','timingkit','timingchain','waterpump','coilpacks','manualswap'); out='#pragma once\n// Our own pictures of the intake, timing, cooling and ignition parts (tools/art/make_part_pictures.py), written by embed_part_art.py.\n#include <cstdint>\n#include <span>\n#include <string_view>\nnamespace gt2::engine_extra_art {\n'; tab=''
for i,n in enumerate(N):
    q=imagequant.quantize_pil_image(Image.open(Path(sys.argv[1])/f'{n}.png').convert('RGBA'),dithering_level=.6,max_colors=160); f=io.BytesIO(); q.convert('RGB').quantize(160,dither=0).save(f,'PNG',optimize=True); d=f.getvalue(); tab+=f'{{"{n}", k{i}}}, '
    out+=f'inline constexpr uint8_t k{i}[] = {{{",".join(map(str,d))}}};\n'; print(n,len(d))
out+='struct Drawing { std::string_view name; std::span<const uint8_t> png; };\ninline constexpr Drawing kDrawings[] = {'+tab[:-2]+'};\ninline std::span<const uint8_t> Find(std::string_view name) {\n    for (const auto& d : kDrawings) if (d.name == name) return d.png;\n    return {};\n}\n} // namespace gt2::engine_extra_art\n'
Path(sys.argv[2]).write_text(out)
