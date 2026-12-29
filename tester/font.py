"""Print font.h: 16x32 glyphs in CP1251 order, leftmost dot = bit 7."""
from PIL import Image, ImageDraw, ImageFont
f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 26)
print("static const unsigned char font[224][64] = {")
for code in range(32, 256):
    ch = bytes([code]).decode("cp1251", "replace")
    im = Image.new("1", (16, 32))
    if ch.isprintable() and ch != "\ufffd":
        ImageDraw.Draw(im).text((0, 25), ch, font=f, fill=1, anchor="ls")
    print("{" + ",".join(map(str, im.tobytes())) + "},")
print("};")
