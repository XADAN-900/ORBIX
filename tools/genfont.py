#!/usr/bin/env python3
"""ORBIX font uretici: DejaVu Sans Mono -> kenar yumusatmali (8-bit alfa) atlaslar.
kucuk: 8x16 hucre, buyuk: 16x32 hucre."""
from PIL import Image, ImageDraw, ImageFont
import sys
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
TR = 'çÇğĞıİöÖşŞüÜ'  # kodlar 128..139
def atlas(name, size, w, h, base):
    f = ImageFont.truetype(FONT, size)
    out = [f"const uint8_t {name}[256][{h}][{w}] = {{"]
    for c in range(256):
        im = Image.new("L", (w, h), 0)
        ch = chr(c) if 32 < c < 127 else (TR[c-128] if 128 <= c < 128+len(TR) else None)
        if ch:
            ImageDraw.Draw(im).text((0, base), ch, font=f, fill=255, anchor="ls")
        px = im.load()
        rows = ["{" + ",".join(str(px[x, y]) for x in range(w)) + "}" for y in range(h)]
        out.append(" {" + ",".join(rows) + "},")
    out.append("};")
    return "\n".join(out)
src = ["/* otomatik uretildi: tools/genfont.py */", "#include <stdint.h>",
       atlas("orbix_font_a", 13, 8, 16, 12), atlas("orbix_font_big", 26, 16, 32, 24)]
open(sys.argv[1], "w").write("\n".join(src) + "\n")
