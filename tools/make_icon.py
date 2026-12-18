"""Draws app/assets/ICON0.PNG (144x80), the picture in the PSP's game menu."""
import sys
from PIL import Image, ImageDraw
S = 6; im = Image.new("RGB", (144 * S, 80 * S), (32, 35, 39)); d = ImageDraw.Draw(im)
def rr(x, y, w, h, r, **k): d.rounded_rectangle([x * S, y * S, (x + w) * S, (y + h) * S], r * S, **k)
def ln(*p, c): d.line([v * S for v in p], fill=c, width=int(2.4 * S), joint="curve"); [d.ellipse([(p[i] - 1.2) * S, (p[i + 1] - 1.2) * S, (p[i] + 1.2) * S, (p[i + 1] + 1.2) * S], fill=c) for i in range(0, len(p), 2)]
rr(22, 13, 24, 12, 5, fill=(58, 63, 70)); rr(98, 13, 24, 12, 5, fill=(58, 63, 70))
rr(10, 18, 124, 46, 20, fill=(14, 15, 17), outline=(90, 97, 106), width=S)
white = (241, 243, 245)
for dx, dy in ((0, -7), (0, 7), (-7, 0), (7, 0)): rr(33 + dx - 3.2, 41 + dy - 3.2, 6.4, 6.4, 1.8, fill=white)
cx, cy, g = 110, 41, 10.5
ln(cx, cy - g - 3.6, cx + 3.8, cy - g + 2.8, cx - 3.8, cy - g + 2.8, cx, cy - g - 3.6, c=(60, 203, 156))
d.ellipse([(cx + g - 3.9) * S, (cy - 3.9) * S, (cx + g + 3.9) * S, (cy + 3.9) * S], outline=(255, 107, 107), width=int(2.2 * S))
ln(cx - 3, cy + g - 3, cx + 3, cy + g + 3, c=(127, 176, 255)); ln(cx + 3, cy + g - 3, cx - 3, cy + g + 3, c=(127, 176, 255))
ln(cx - g - 3, cy - 3, cx - g + 3, cy - 3, cx - g + 3, cy + 3, cx - g - 3, cy + 3, cx - g - 3, cy - 3, c=(240, 147, 200))
rr(50, 26, 44, 30, 2.5, fill=(26, 29, 33))
ln(58, 41, 84, 41, c=(94, 211, 154)); ln(77, 34, 84, 41, 77, 48, c=(94, 211, 154))
im.resize((144, 80), Image.LANCZOS).save(sys.argv[1])
