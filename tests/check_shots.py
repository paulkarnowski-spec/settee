"""Measures the screenshots from a test run (see .github/workflows/windows.yml)."""
import sys
from pathlib import Path
from PIL import Image

folder = Path(sys.argv[1])
failures = 0


def check(name, ok, detail):
    global failures
    failures += not ok
    print(("ok    " if ok else "FAIL  ") + name + ": " + str(detail))


def shot(name):
    path = folder / (name + ".png")
    if not path.exists():
        check(name, False, "no screenshot")
        return None
    return Image.open(path).convert("RGB")


def count(image, colour, slack=3):
    return sum(n for n, c in image.getcolors(1 << 24) if all(abs(a - b) <= slack for a, b in zip(c, colour)))


def bands(image):
    # The middle of each band, whatever the screen's shape; the video is 16:9.
    w, h = image.size
    vw = min(w, h * 16 // 9)
    y = h // 2 - vw * 9 // 16 // 4
    return [image.getpixel(((w - vw) // 2 + vw * (2 * i + 1) // 16, y)) for i in range(8)]


CREAM = (0xF3, 0xEF, 0xE6)      # whatever has focus
CREAM_PQ = (145, 144, 142)      # the same at 203 nits in HDR10
for name in ("home", "settings", "home2"):
    if im := shot(name):
        n = count(im, CREAM)
        # Text is cream too, but never this much of it... except on a focused row.
        least = 6000 if name == "settings" else 1000
        check(name + " has something focused", n > least * im.width / 1280, f"{im.size}, {n} pixels")
if im := shot("thumbs"):
    vivid = sum(n for n, c in im.getcolors(1 << 24) if max(c) - min(c) > 120)
    check("thumbnails show a picture", vivid > 2000, f"{vivid} vivid pixels")
for name, what in ("sdr", "SDR video"), ("rtx", "video plays on when RTX can't start"):
    if im := shot(name):
        vivid = sum(n for n, c in im.getcolors(1 << 24) if max(c) - min(c) > 120)
        check(what, vivid > im.width * im.height // 8, f"{vivid} vivid pixels")
if im := shot("hdr"):
    b = [c[1] for c in bands(im)]
    check("HDR on an SDR screen", b == sorted(b) and b[0] < 6 and b[4] > 100 and b[7] > 235, b)
if im := shot("simhdr"):
    b = bands(im)
    want = [round(255 * i / 8) for i in range(8)]
    check("HDR reaches an HDR screen unchanged", all(abs(v - w) <= 3 for c, w in zip(b, want) for v in c),
          f"{[c[1] for c in b]}, want {want}")
if im := shot("simhdr-panel"):
    check("interface brightness in HDR", count(im, CREAM_PQ, 2) > 5000 * im.width / 1280 and count(im, CREAM, 2) < 200,
          f"{count(im, CREAM_PQ, 2)} pixels")
if im := shot("hdrpreview"):
    # The film's red band is far to the left; here it can only be the preview's.
    w, h = im.size
    u = min(w / 1920, h / 1080)
    part = im.crop((int(w - 495 * u), int(h - 440 * u), int(w - 90 * u), int(h - 330 * u)))
    red = sum(n for n, (r, g, b) in part.getcolors(1 << 24) if r > g + 25 and r > b + 25)
    check("seek preview shows in HDR", red > part.width * part.height // 12, f"{red} of {part.width * part.height} pixels")
sys.exit(failures > 0)
