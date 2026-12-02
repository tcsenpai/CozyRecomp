"""Cozy launcher icon (original art: campfire on a night-teal tile). Writes mipmap-*/ic_launcher.png."""
from PIL import Image, ImageDraw
S = 768
im = Image.new("RGBA", (S, S))
d = ImageDraw.Draw(im)
for y in range(S):  # vertical gradient, deep teal to purple
    t = y / S
    d.line([(0, y), (S, y)], fill=(int(24 + 50 * t), int(50 - 10 * t), int(80 + 20 * t), 255))
for sx, sy, r in [(120, 120, 7), (640, 90, 6), (560, 220, 5), (200, 260, 4), (690, 300, 5)]:
    d.ellipse([sx - r, sy - r, sx + r, sy + r], fill=(255, 245, 200, 255))  # stars
d.ellipse([-100, 600, S + 100, S + 300], fill=(34, 70, 60, 255))  # ground
d.line([(190, 640), (580, 560)], fill=(110, 70, 40, 255), width=46)  # logs
d.line([(190, 560), (580, 640)], fill=(130, 85, 50, 255), width=46)
def flame(cx, base, h, w, col):
    d.polygon([(cx - w, base), (cx - w * .6, base - h * .45), (cx - w * .2, base - h * .55), (cx, base - h),
               (cx + w * .25, base - h * .55), (cx + w * .7, base - h * .4), (cx + w, base)], fill=col)
    d.ellipse([cx - w, base - w, cx + w, base + w], fill=col)
flame(384, 590, 330, 130, (232, 90, 40, 255))
flame(384, 590, 230, 90, (250, 160, 50, 255))
flame(384, 590, 130, 52, (255, 232, 140, 255))
for dens, px in [("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)]:
    im.resize((px, px), Image.LANCZOS).save(f"android/app/src/main/res/mipmap-{dens}/ic_launcher.png")
im.resize((512, 512), Image.LANCZOS).save("out/icon_preview.png")
