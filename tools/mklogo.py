#!/usr/bin/env python3
"""Boot logo of the head unit (mtd partition "logo", written by /application/bin/changelogo).

Format (see docs/reverse.md): "PART" container holding one entry "logo.bin" = "OGOL" header
(1920x720, format 3) followed by raw BGRA pixels.

  mklogo.py x1 assets/home/car_off.png out.png      render the X1 boot picture (night home look)
  mklogo.py pack in.png logo.bin                     PNG (1920x720) -> partition image
  mklogo.py unpack logo.bin out.png                  partition image -> PNG (check / backup)
"""
import struct
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

W, H = 1920, 720
# wheel contact points on the car picture scaled to 910 px wide (measured on car_off.png)
CONTACT_FRONT, CONTACT_REAR = (391, 448), (828, 348)
ENTRY = 'logo.bin'


def pack(png, out):
    im = Image.open(png).convert('RGBA')
    if im.size != (W, H):
        raise SystemExit('image must be %dx%d, got %dx%d' % (W, H, *im.size))
    r, g, b, a = im.split()
    raw = Image.merge('RGBA', (b, g, r, a)).tobytes()          # BGRA
    ogol = b'OGOL' + struct.pack('<7I', 0, 0, W, H, 3, 0, 0) + raw
    name = ENTRY.encode().ljust(32, b'\0')
    head = b'PART' + struct.pack('<3I', 0x30 + len(ogol), 0x10, 0x20) + name[:24]
    # header layout observed: magic, total, 0x10, 0x20, name(24) .. entry size, entry offset
    head = head.ljust(0x28, b'\0') + struct.pack('<2I', len(ogol), 0x30)
    assert len(head) == 0x30
    open(out, 'wb').write(head + ogol)
    return len(head) + len(ogol)


def unpack(path, out):
    d = open(path, 'rb').read()
    if d[:4] != b'PART':
        raise SystemExit('not a PART image')
    off = struct.unpack('<I', d[0x2c:0x30])[0]
    magic, _, _, w, h, fmt, _, _ = struct.unpack('<4s7I', d[off:off + 0x20])
    if magic != b'OGOL' or fmt != 3:
        raise SystemExit('unexpected logo header %r fmt %d' % (magic, fmt))
    im = Image.frombytes('RGBA', (w, h), d[off + 0x20:off + 0x20 + w * h * 4], 'raw', 'BGRA')
    im.convert('RGB').save(out)


def glow(img, cx, cy, rx, ry, rgba):
    layer = Image.new('RGBA', img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).ellipse((cx - rx, cy - ry, cx + rx, cy + ry), fill=rgba)
    layer = layer.filter(ImageFilter.GaussianBlur(min(rx, ry) * 0.55))
    img.alpha_composite(layer)


def render_x1(car_png, out):
    # Same composition as the first frame of the home screen at night (theme.cpp).
    img = Image.new('RGBA', (W, H))
    top, bottom = (0x07, 0x09, 0x0C), (0x05, 0x06, 0x08)
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / (H - 1)
        d.line([(0, y), (W, y)], fill=tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,))
    glow(img, int(0.35 * W), 0, int(W * 0.30), int(H * 0.50), (56, 120, 210, 110))
    glow(img, int(0.85 * W), int(0.90 * H), int(W * 0.28), int(H * 0.45), (214, 130, 60, 60))
    car = Image.open(car_png).convert('RGBA')
    car = car.resize((910, round(car.height * 910 / car.width)), Image.LANCZOS)
    x, y = 505, 168
    # ground line through the two wheel contacts (3/4 view => tilted), car-local coordinates
    (fx, fy), (rx, ry) = CONTACT_FRONT, CONTACT_REAR
    k = (ry - fy) / (rx - fx)
    c0 = fy - k * fx                                   # L(x) = c0 + k*x
    # reflection: mirror each column about L(x)  ->  src(X, Y) = (X, 2L(X) - Y)
    fade = Image.new('L', car.size)
    fp = fade.load()
    for yy in range(car.height):
        for xx in range(0, car.width, 2):
            d = (c0 + k * xx) - yy                     # height above the ground line
            v = max(0, int(62 * (1 - d / (car.height * 0.33)))) if d >= 0 else 62
            fp[xx, yy] = v
            if xx + 1 < car.width:
                fp[xx + 1, yy] = v
    src = car.copy()
    src.putalpha(ImageChops.multiply(car.getchannel('A'), fade))
    canvas_h = car.height * 2
    refl = src.transform((car.width, canvas_h), Image.AFFINE, (1, 0, 0, 2 * k, -1, 2 * c0), Image.BICUBIC)
    img.alpha_composite(refl, (x, y))
    # contact shadow: soft dark ellipse along the ground line
    import math
    pad = 120
    length = math.hypot(rx - 40, ry - (c0 + k * 40)) + 160
    layer = Image.new('RGBA', (int(length) + 2 * pad, 2 * pad + 60), (0, 0, 0, 0))
    ImageDraw.Draw(layer).ellipse((pad, pad, pad + length, pad + 60), fill=(0, 0, 0, 225))
    layer = layer.filter(ImageFilter.GaussianBlur(22))
    layer = layer.rotate(-math.degrees(math.atan(k)), resample=Image.BICUBIC, expand=True)
    mx, my = (40 + rx) / 2 + 30, c0 + k * ((40 + rx) / 2 + 30) - 6
    img.alpha_composite(layer, (int(x + mx - layer.width / 2), int(y + my - layer.height / 2)))
    img.alpha_composite(car, (x, y))
    img.convert('RGB').save(out)


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'pack':
        print('%d bytes -> %s' % (pack(sys.argv[2], sys.argv[3]), sys.argv[3]))
    elif cmd == 'unpack':
        unpack(sys.argv[2], sys.argv[3])
    elif cmd == 'x1':
        render_x1(sys.argv[2], sys.argv[3])
    else:
        print(__doc__)
