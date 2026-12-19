#!/usr/bin/env python3
"""ORBIS font uretici: DejaVu Sans Mono -> kenar yumusatmali (8-bit alfa) atlaslar.
kucuk: 8x16 hucre, buyuk: 16x32 hucre."""
from PIL import Image, ImageDraw, ImageFont
import sys
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
def atlas(name, size, w, h, base):
    f = ImageFont.truetype(FONT, size)
    out = [f"const uint8_t {name}[128][{h}][{w}] = {{"]
    for c in range(128):
        im = Image.new("L", (w, h), 0)
        if 32 < c < 127:
            ImageDraw.Draw(im).text((0, base), chr(c), font=f, fill=255, anchor="ls")
        px = im.load()
        rows = ["{" + ",".join(str(px[x, y]) for x in range(w)) + "}" for y in range(h)]
        out.append(" {" + ",".join(rows) + "},")
    out.append("};")
    return "\n".join(out)
src = ["/* otomatik uretildi: tools/genfont.py */", "#include <stdint.h>",
       atlas("orbis_font_a", 13, 8, 16, 12), atlas("orbis_font_big", 26, 16, 32, 24)]
open(sys.argv[1], "w").write("\n".join(src) + "\n")
