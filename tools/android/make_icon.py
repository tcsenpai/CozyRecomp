"""Cozy launcher icon (original art: campfire on a night-teal tile).
Run from the repo root. Writes the legacy + round mipmap PNGs, the adaptive icon layers (background / foreground /
monochrome, mipmap-anydpi-v26 + drawable-nodpi), docs/icon/icon_1024.png (the in-game window icon) and out/icon_preview.png."""
from PIL import Image, ImageDraw
S = 768
RES = "android/app/src/main/res"

def sky(d):
    for y in range(S):  # vertical gradient, deep teal to purple
        t = y / S
        d.line([(0, y), (S, y)], fill=(int(24 + 50 * t), int(50 - 10 * t), int(80 + 20 * t), 255))
    for sx, sy, r in [(120, 120, 7), (640, 90, 6), (560, 220, 5), (200, 260, 4), (690, 300, 5)]:
        d.ellipse([sx - r, sy - r, sx + r, sy + r], fill=(255, 245, 200, 255))  # stars

def fire(d, mono=False):
    c = lambda col: (0, 0, 0, 255) if mono else col
    d.line([(190, 640), (580, 560)], fill=c((110, 70, 40, 255)), width=46)  # logs
    d.line([(190, 560), (580, 640)], fill=c((130, 85, 50, 255)), width=46)
    def flame(cx, base, h, w, col):
        d.polygon([(cx - w, base), (cx - w * .6, base - h * .45), (cx - w * .2, base - h * .55), (cx, base - h),
                   (cx + w * .25, base - h * .55), (cx + w * .7, base - h * .4), (cx + w, base)], fill=col)
        d.ellipse([cx - w, base - w, cx + w, base + w], fill=col)
    flame(384, 590, 330, 130, c((232, 90, 40, 255)))
    if not mono:  # the monochrome layer is one silhouette
        flame(384, 590, 230, 90, (250, 160, 50, 255))
        flame(384, 590, 130, 52, (255, 232, 140, 255))

def layer(mono=False):
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0)); fire(ImageDraw.Draw(im), mono)
    return im

# full-bleed legacy tile
tile = Image.new("RGBA", (S, S)); d = ImageDraw.Draw(tile); sky(d)
d.ellipse([-100, 600, S + 100, S + 300], fill=(34, 70, 60, 255))  # ground
tile.alpha_composite(layer())

# adaptive layers: 108dp canvas at xxxhdpi = 432px, content kept inside the central 66% safe zone
A = 432
bg = Image.new("RGBA", (S, S)); d = ImageDraw.Draw(bg); sky(d)
d.ellipse([-100, 600, S + 100, S + 300], fill=(34, 70, 60, 255))
bg.resize((A, A), Image.LANCZOS).save(f"{RES}/drawable-nodpi/ic_launcher_background.png")
def fit(im):
    box = (150, 250, 620, 700)  # fire bbox
    c = im.crop(box); k = 270 / max(c.size); c = c.resize((int(c.width * k), int(c.height * k)), Image.LANCZOS)
    out = Image.new("RGBA", (A, A), (0, 0, 0, 0)); out.alpha_composite(c, ((A - c.width) // 2, (A - c.height) // 2))
    return out
fit(layer()).save(f"{RES}/drawable-nodpi/ic_launcher_foreground.png")
fit(layer(True)).save(f"{RES}/drawable-nodpi/ic_launcher_monochrome.png")

for dens, px in [("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)]:
    im = tile.resize((px, px), Image.LANCZOS)
    im.save(f"{RES}/mipmap-{dens}/ic_launcher.png")
    m = Image.new("L", (px * 4, px * 4), 0); ImageDraw.Draw(m).ellipse([0, 0, px * 4 - 1, px * 4 - 1], fill=255)
    r = im.copy(); r.putalpha(m.resize((px, px), Image.LANCZOS)); r.save(f"{RES}/mipmap-{dens}/ic_launcher_round.png")
tile.resize((1024, 1024), Image.LANCZOS).save("docs/icon/icon_1024.png")  # window icon (runtime/paths.c icon.png)
tile.resize((512, 512), Image.LANCZOS).save("out/icon_preview.png")
