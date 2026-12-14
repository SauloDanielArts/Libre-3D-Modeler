# Libre 3D Modeler icon generator.
#   python desktop/icons/make_icon.py <folder>  -> i32.png, i16.png and preview.png
# The program icons are i32.png scaled 2x / 8x (64, 256) and i16.png scaled 3x (48), without smoothing.
# draws the Libre 3D Modeler icon: a winking, smiling pixel-art cube
import sys
from PIL import Image
O = (70, 74, 116, 255)       # outline (the LibreSprite navy)
W = (255, 255, 255, 255)     # front face
SH = (190, 195, 232, 255)    # front face shade
T = (226, 230, 248, 255)     # top face
R = (113, 118, 169, 255)     # right face
RD = (92, 97, 146, 255)      # right face, lower shade
P = (240, 150, 170, 255)     # blush
TG = (226, 96, 120, 255)     # tongue

def cube(n, f0, f1, ft, fb, d):
    px = {}
    # top face
    for k in range(d + 1):
        y = ft - k
        for x in range(f0 + k, f1 + k + 1):
            edge = k == d or x == f0 + k or x == f1 + k
            px[(x, y)] = O if edge else T
    # right face
    for k in range(d + 1):
        x = f1 + k
        for y in range(ft - k, fb - k + 1):
            edge = k == d or y == ft - k or y == fb - k
            px[(x, y)] = O if edge else (RD if y > (ft + fb) // 2 - k + (fb - ft) // 4 else R)
    # front face
    for y in range(ft, fb + 1):
        for x in range(f0, f1 + 1):
            edge = x in (f0, f1) or y in (ft, fb)
            px[(x, y)] = O if edge else (SH if y >= fb - max(1, (fb - ft) // 8) else W)
    return px

def img(n, px, marks):
    im = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    for (x, y), c in px.items():
        if 0 <= x < n and 0 <= y < n: im.putpixel((x, y), c)
    for c, pts in marks:
        for x, y in pts: im.putpixel((x, y), c)
    return im

def icon32():
    px = cube(32, 1, 22, 9, 30, 8)
    eyeL = [(x, y) for x in (6, 7) for y in (14, 15, 16)]                   # open eye
    eyeR = [(14, 16), (15, 15), (16, 14), (17, 14), (18, 15), (19, 16)]       # winking: ^
    mouth = [(5, 20), (18, 20)] + [(x, 21) for x in range(5, 19)] + \
            [(x, 22) for x in range(6, 18)] + [(x, 23) for x in range(7, 17)] + [(x, 24) for x in range(9, 15)]
    tongue = [(x, 23) for x in range(10, 14)] + [(x, 22) for x in range(11, 13)]
    blush = [(3, 19), (4, 19), (19, 19), (20, 19)]
    shine = [(4, 12), (4, 13), (5, 12)]
    return img(32, px, [(O, eyeL), (O, eyeR), (O, mouth), (TG, tongue), (P, blush), (T, shine)])

def icon16():
    px = cube(16, 0, 11, 4, 15, 4)
    eyeL = [(3, 7), (3, 8)]
    eyeR = [(7, 8), (8, 7), (9, 8)]
    mouth = [(2, 10), (9, 10)] + [(x, 11) for x in range(2, 10)] + [(x, 12) for x in range(3, 9)]
    tongue = [(5, 12), (6, 12)]
    return img(16, px, [(O, eyeL), (O, eyeR), (O, mouth), (TG, tongue)])

if __name__ == '__main__':
    out = sys.argv[1]
    a, b = icon32(), icon16()
    a.save(out + '/i32.png'); b.save(out + '/i16.png')
    sheet = Image.new('RGBA', (32 * 8 + 16 * 8 + 24, 32 * 8), (60, 60, 70, 255))
    sheet.paste(a.resize((256, 256), Image.NEAREST), (0, 0), a.resize((256, 256), Image.NEAREST))
    sheet.paste(b.resize((128, 128), Image.NEAREST), (280, 0), b.resize((128, 128), Image.NEAREST))
    sheet.paste(a, (280, 150), a); sheet.paste(b, (330, 150), b)
    sheet.save(out + '/preview.png')
