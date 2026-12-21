# Makes the Google Play screenshots (1920x1080, 16:9) from renders and app captures.
# Saves N.png and a layered N.psd per shot.
# Usage: python make_screenshots.py [pt|en]
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from psd_writer import write_psd

HERE = Path(__file__).parent
REN = HERE / "exemplos" / "renders"
BG = HERE.parent / "background-1920x1080.png"
FONT_B = "C:/Windows/Fonts/segoeuib.ttf"
FONT_R = "C:/Windows/Fonts/segoeui.ttf"
W, H = 1920, 1080

TEXT = {
    "pt": [
        ("Pixel art + 3D low-poly", "Modele, pinte a textura e anime no mesmo app"),
        ("Personagens com esqueleto", "Rig, poses, ações e keyframes"),
        ("Cenários e props", "Modelos low-poly com textura em pixel art"),
        ("Feito para tablet", "Caneta, toque e atalhos na tela"),
        ("Edição de UV e pintura", "Pinte direto no modelo com as ferramentas de pixel art"),
    ],
    "en": [
        ("Pixel art + low-poly 3D", "Model, paint the texture and animate in one app"),
        ("Rigged characters", "Bones, poses, actions and keyframes"),
        ("Scenery and props", "Low-poly models with pixel-art textures"),
        ("Made for tablets", "Pen, touch and on-screen shortcuts"),
        ("UV editing and painting", "Paint right on the model with pixel-art tools"),
    ],
}


def crop(path):
    im = Image.open(path).convert("RGBA")
    return im.crop(im.getbbox())


def fit(im, w, h):
    im = im.copy()
    s = min(w / im.width, h / im.height)
    return im.resize((max(1, int(im.width * s)), max(1, int(im.height * s))), Image.LANCZOS)


class Doc:
    """A list of full-size RGBA layers, saved as PNG and as layered PSD."""

    def __init__(self):
        self.layers = []

    def add(self, name, im, x=0, y=0):
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        layer.paste(im, (x, y))
        self.layers.append((name, layer))

    def flat(self):
        out = Image.new("RGBA", (W, H), (0, 0, 0, 255))
        for _, im in self.layers:
            out.alpha_composite(im)
        return out.convert("RGB")


def background(doc):
    doc.add("Background", Image.open(BG).convert("RGBA").resize((W, H)))
    doc.add("Background shade", Image.new("RGBA", (W, H), (20, 12, 40, 90)))


def shadowed(doc, name, im, x, y):
    sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
    sh.putalpha(im.getchannel("A").point(lambda a: int(a * 0.45)))
    pad = Image.new("RGBA", (im.width + 80, im.height + 80), (0, 0, 0, 0))
    pad.alpha_composite(sh, (40, 40))
    doc.add(name + " shadow", pad.filter(ImageFilter.GaussianBlur(14)), x + 10 - 40, y + 16 - 40)
    doc.add(name, im, x, y)


def caption(doc, title, sub):
    for text, font, yy, col, name in ((title, ImageFont.truetype(FONT_B, 84), 50, (255, 255, 255), "Title"),
                                      (sub, ImageFont.truetype(FONT_R, 46), 155, (200, 225, 255), "Subtitle")):
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        x = (W - d.textlength(text, font=font)) / 2
        d.text((x + 3, yy + 4), text, font=font, fill=(10, 5, 25))
        d.text((x, yy), text, font=font, fill=col)
        doc.add(name, layer)


def hero(t):
    doc = Doc()
    background(doc)
    m = fit(crop(REN / "fin-mascot33.png"), 700, 700)
    shadowed(doc, "Mascot", m, (W - m.width) // 2, 300)
    caption(doc, *t)
    return doc


def lineup(t, files, box_h):
    doc = Doc()
    background(doc)
    ims = [fit(crop(REN / f), 560, box_h) for f in files]
    gap = 60
    total = sum(i.width for i in ims) + gap * (len(ims) - 1)
    x = (W - total) // 2
    for f, im in zip(files, ims):
        shadowed(doc, f[4:-4], im, x, 1020 - im.height)
        x += im.width + gap
    caption(doc, *t)
    return doc


def app_shot(t, file):
    doc = Doc()
    background(doc)
    shot = fit(Image.open(REN / file).convert("RGBA"), 1500, 800)
    x, y = (W - shot.width) // 2, 245
    frame = Image.new("RGBA", (shot.width + 24, shot.height + 24), (15, 10, 30, 255))
    shadowed(doc, "Frame", frame, x - 12, y - 12)
    doc.add("App screen", shot, x, y)
    caption(doc, *t)
    return doc


def main():
    lang = sys.argv[1] if len(sys.argv) > 1 else "pt"
    t = TEXT[lang]
    out = HERE / "screenshots" / lang
    out.mkdir(parents=True, exist_ok=True)
    shots = [
        hero(t[0]),
        lineup(t[1], ["fin-cordelista.png", "fin-saci.png", "fin-onca.png"], 640),
        lineup(t[2], ["fin-Arvore_Ipe.png", "fin-Casa_Cordelista_N1.png", "fin-Igreja_N2.png"], 600),
        app_shot(t[3], "c-tablet.png"),
        app_shot(t[4], "c-uv.png"),
    ]
    for i, doc in enumerate(shots, 1):
        flat = doc.flat()
        flat.save(out / f"{i}.png")
        write_psd(str(out / f"{i}.psd"), (W, H), doc.layers, flat)
        print(out / f"{i}.png")


if __name__ == "__main__":
    main()
