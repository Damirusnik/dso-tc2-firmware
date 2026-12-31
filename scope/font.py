"""Print font.h: 8x16 glyphs in CP1251 order from code 32, leftmost dot = bit 7."""
from PIL import Image, ImageDraw, ImageFont
f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 13)
print("static const unsigned char font[224][16] = {")
for code in range(32, 256):
    ch = bytes([code]).decode("cp1251", "replace")
    im = Image.new("1", (8, 16))
    if ch.isprintable() and ch != "\ufffd":
        ImageDraw.Draw(im).text((0, 12), ch, font=f, fill=1, anchor="ls")
    print("{" + ",".join(map(str, im.tobytes())) + "},")
print("};")
