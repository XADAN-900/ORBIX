#!/usr/bin/env python3
"""ORBIS 8x16 bitmap font uretici (DejaVu Sans Mono -> C dizisi)."""
from PIL import Image, ImageDraw, ImageFont
import sys
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
f = ImageFont.truetype(FONT, 13)
out = ["/* otomatik uretildi: tools/genfont.py */", "#include <stdint.h>",
       "const uint8_t orbis_font[128][16] = {"]
for c in range(128):
    rows = [0]*16
    if 32 <= c < 127:
        im = Image.new("L", (8, 16), 0)
        d = ImageDraw.Draw(im)
        d.text((0, -2), chr(c), font=f, fill=255, anchor="la")
        px = im.load()
        for y in range(16):
            for x in range(8):
                if px[x, y] > 110:
                    rows[y] |= 0x80 >> x
    out.append("  {" + ",".join("0x%02x" % r for r in rows) + "},")
out.append("};")
open(sys.argv[1], "w").write("\n".join(out) + "\n")
