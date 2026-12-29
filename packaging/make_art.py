#!/usr/bin/env python3
"""Draws the app icon and the Steam library artwork. Needs Pillow.
Run from the repository root; the results are committed."""
from PIL import Image, ImageDraw, ImageFilter, ImageFont

GROUND, CREAM, LAMP, SOFA = (16, 21, 26), (243, 239, 230), (255, 180, 84), (62, 104, 110)
SS = 4


def scene(w, h, unit, cx, cy, glow=1.0):
    """A small sofa under lamplight. `unit` is the sofa's width."""
    img = Image.new("RGB", (w * SS, h * SS), GROUND)
    light = Image.new("L", (w, h), 0)
    r = unit * 0.95 * glow
    ImageDraw.Draw(light).ellipse([cx - r, cy - unit * .35 - r, cx + r, cy - unit * .35 + r], fill=120)
    light = light.filter(ImageFilter.GaussianBlur(unit * .33)).resize(img.size)
    img = Image.composite(Image.new("RGB", img.size, LAMP), img, light.point(lambda v: int(v * .55)))
    sofa(ImageDraw.Draw(img), unit * SS, cx * SS, cy * SS)
    return img.resize((w, h), Image.LANCZOS)


def sofa(d, u, cx, cy):
    def box(x0, y0, x1, y1, r, c):
        d.rounded_rectangle([cx + x0 * u, cy + y0 * u, cx + x1 * u, cy + y1 * u], r * u, fill=c)
    dark = tuple(int(c * .72) for c in SOFA)
    for x in (-.36, .31):
        box(x, .24, x + .05, .36, .02, CREAM)
    box(-.38, -.26, .38, .2, .1, dark)
    # the play button is the cushion
    d.polygon([(cx - .075 * u, cy - .17 * u), (cx - .075 * u, cy + .05 * u), (cx + .115 * u, cy - .06 * u)], fill=LAMP)
    box(-.36, .08, .36, .27, .05, SOFA)
    box(-.5, -.08, -.33, .28, .08, SOFA)
    box(.33, -.08, .5, .28, .08, SOFA)


def font(size):
    return ImageFont.truetype("assets/fonts/Figtree_700Bold.ttf", size)


def word(img, x, y, size, anchor="mm"):
    ImageDraw.Draw(img).text((x, y), "Settee", font=font(size), fill=CREAM, anchor=anchor)
    return img


icon = scene(1024, 1024, 760, 512, 500)
mask = Image.new("L", (1024, 1024), 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, 1023, 1023], 220, fill=255)
icon.putalpha(mask)
icon.resize((256, 256), Image.LANCZOS).save("assets/icon.png")
icon.save("packaging/settee.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
word(scene(600, 900, 400, 300, 400), 300, 690, 120).save("assets/steam/portrait.png")
word(scene(920, 430, 300, 250, 215), 610, 215, 118).save("assets/steam/landscape.png")
scene(1920, 620, 420, 1400, 330, 1.5).save("assets/steam/hero.png")
word(Image.new("RGBA", (640, 220), (0, 0, 0, 0)), 320, 110, 180).save("assets/steam/logo.png")
