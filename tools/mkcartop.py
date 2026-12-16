#!/usr/bin/env python3
"""Radar view car: top view of the X1 from a line-drawing template (white background).

Usage: mkcartop.py [--drawing] <template image> <x0> <y0> <x1> <y1> <rotation> [out.png]
  --drawing : keep the drawing as is (white body, grey glass, lines), only the outside becomes
              transparent (flood fill from the corners); recoloured like the car (mineral grey body, tinted glass).
     tools/mkcartop.py --drawing template.png 0 0 511 1089 180
  crop box = the top view in the template; rotation in degrees, counter-clockwise, to bring the
  nose up (nose left in the template -> -90 :
     tools/mkcartop.py template.gif 995 776 3112 1747 -90)
  then line art -> light strokes on transparent:
  alpha = darkness (white body and background vanish, lines and glass stay), colour = light grey.
Needs Pillow (python3-pil). Output: assets/home/car_top.png, 256 px tall (RadarView size).
"""
import sys
from PIL import Image, ImageDraw, ImageOps

drawing = '--drawing' in sys.argv
if drawing:
    sys.argv.remove('--drawing')
src, box = sys.argv[1], tuple(int(v) for v in sys.argv[2:6])
rot = int(sys.argv[6])
out = sys.argv[7] if len(sys.argv) > 7 else 'assets/home/car_top.png'
if drawing:
    img = Image.open(src).convert('RGB').crop(box).rotate(rot, expand=True, fillcolor=(255, 255, 255))
    rgba = img.convert('RGBA')
    for corner in ((0, 0), (img.width - 1, 0), (0, img.height - 1), (img.width - 1, img.height - 1)):
        ImageDraw.floodfill(rgba, corner, (255, 0, 255, 0), thresh=24)   # outside -> transparent marker
    # colour like the car (home photo: mineral grey, #222b35 in the shade .. #656f79 lit): the
    # drawing's greys are mapped by luminance: white body -> BODY, grey glass -> tinted, lines -> dark
    BODY, GLASS, LINE = (0x58, 0x60, 0x6a), (0x22, 0x27, 0x2e), (0x10, 0x12, 0x15)
    def tone(l):
        if l >= 199:   # glass (199) .. body (255)
            t = (l - 199) / 56.0
            return tuple(int(GLASS[i] + (BODY[i] - GLASS[i]) * t) for i in range(3))
        t = l / 199.0  # lines .. glass
        return tuple(int(LINE[i] + (GLASS[i] - LINE[i]) * t) for i in range(3))
    px = rgba.load()
    for y in range(rgba.height):
        for x in range(rgba.width):
            r, g, b, a = px[x, y]
            px[x, y] = (0, 0, 0, 0) if a == 0 else tone((r * 299 + g * 587 + b * 114) // 1000) + (255,)
    rgba = rgba.resize((round(rgba.width * 256 / rgba.height), 256), Image.LANCZOS)
    rgba.save(out, optimize=True)
    print(out, rgba.size)
    raise SystemExit
img = Image.open(src).convert('L').crop(box).rotate(rot, expand=True, fillcolor=255)
img = img.resize((round(img.width * 256 / img.height), 256), Image.LANCZOS)   # drawn 256 px tall: no runtime scaling
alpha = ImageOps.invert(img).point(lambda v: min(255, int(v * 1.6)))   # darker = more opaque
car = Image.new('RGBA', img.size, (0xE6, 0xEA, 0xEF, 0))
car.putalpha(alpha)
car.save(out, optimize=True)
print(out, car.size)
