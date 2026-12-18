"""Turns a TrueType font into app/font_data.h. Only needed to change the font.
   python3 make_font.py medium.ttf semibold.ttf ../app/font_data.h"""
import sys
from PIL import Image, ImageDraw, ImageFont

SIZES = [("font_small", 0, 14), ("font_big", 1, 22), ("font_huge", 1, 40)]

def main(medium, semibold, out):
    data, glyphs, fonts = bytearray(), [], []
    for name, which, size in SIZES:
        f = ImageFont.truetype([medium, semibold][which], size)
        ascent, descent = f.getmetrics()
        fonts.append((name, len(glyphs), ascent, ascent + descent))
        for c in range(32, 127):
            ch = chr(c)
            x0, y0, x1, y1 = f.getbbox(ch)
            w, h = max(0, x1 - x0), max(0, y1 - y0)
            at = len(data)
            if w and h:
                im = Image.new("L", (w, h))
                ImageDraw.Draw(im).text((-x0, -y0), ch, fill=255, font=f)
                data += im.tobytes()
            glyphs.append((at, w, h, x0, y0, round(f.getlength(ch)) + (ch == " ")))
    with open(out, "w") as o:
        o.write("/* Made by tools/make_font.py from Barlow (SIL Open Font License, see LICENSES.txt). */\n")
        o.write("static const Glyph k_glyphs[] = {\n")
        for g in glyphs: o.write("    { %d, %d, %d, %d, %d, %d },\n" % g)
        o.write("};\n")
        for n, first, asc, line in fonts:
            o.write("static const Font %s = { &k_glyphs[%d], %d, %d };\n" % (n, first, asc, line))
        o.write("static const uint8_t k_glyph_data[%d] = {\n" % len(data))
        for i in range(0, len(data), 24): o.write(",".join(map(str, data[i:i + 24])) + ",\n")
        o.write("};\n")
main(*sys.argv[1:])
