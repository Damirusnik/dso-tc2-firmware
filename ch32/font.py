"""Print font.h: 8x16 glyphs, leftmost dot = bit 7, only the characters that the given sources use in strings (CP1251)."""
import re, sys
from PIL import Image, ImageDraw, ImageFont
used = set("0123456789 ?-.,:%=+/")
for p in sys.argv[1:]:
    for s in re.findall(r'"((?:[^"\\\n]|\\.)*)"', open(p, encoding="utf-8").read()): used |= {c for c in s if c.isprintable()}
codes = sorted({c.encode("cp1251")[0] for c in used if c.encode("cp1251", "ignore")} - set(range(32)))
f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 13)
print("static const unsigned char font[%d][16] = {" % (len(codes) + 1)); print("{0},")
for code in codes:
    im = Image.new("1", (8, 16)); ImageDraw.Draw(im).text((0, 12), bytes([code]).decode("cp1251"), font=f, fill=1, anchor="ls")
    print("{" + ",".join(map(str, im.tobytes())) + "},")
print("};\nstatic const unsigned char fontmap[224] = {" + ",".join(str(codes.index(c) + 1 if c in codes else 0) for c in range(32, 256)) + "};")
