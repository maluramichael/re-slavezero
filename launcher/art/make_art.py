# The picture on the front of the launcher's box while there is no game folder: a walking machine of our own among
# night towers, drawn from shapes, so that the repository holds nothing of the game. Run after a change:
#   uv run --no-project --with pillow launcher/art/make_art.py
#   pwsh -File tools/make-icon.ps1 -Out <any.ico> -Png launcher/art/icon.png
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).resolve().parent
SCALE = 2  # drawn twice as large and scaled down, for smooth edges
W, H = 900, 1000
SKY_TOP, SKY_LOW = (8, 14, 20), (30, 78, 86)
ACCENT, PALE = (79, 214, 200), (190, 248, 240)
HULL, SHADE, EDGE = (26, 38, 46), (15, 22, 28), (58, 92, 100)


def pts(*points):
    return [(x * SCALE, y * SCALE) for x, y in points]


def box(d, x0, y0, x1, y1, fill):
    d.rectangle(pts((x0, y0), (x1, y1)), fill=fill)


def towers(d, rng, base, low, high, colour, lit):
    x = -20
    while x < W:
        width, top = rng.randint(34, 86), rng.randint(low, high)
        box(d, x, top, x + width, base, colour)
        box(d, x + width // 3, top - rng.randint(8, 46), x + width // 3 + 7, top, colour)
        for wy in range(top + 14, base - 10, 22):
            for wx in range(x + 8, x + width - 10, 14):
                if rng.random() < lit:
                    box(d, wx, wy, wx + 5, wy + 8, rng.choice([ACCENT, PALE, (232, 160, 90)]))
        x += width + rng.randint(2, 14)


def machine(d, cx):
    def poly(points, fill):
        d.polygon(pts(*[(cx + x, y) for x, y in points]), fill=fill)
        d.line(pts(*[(cx + x, y) for x, y in points + points[:1]]), fill=EDGE, width=3 * SCALE)

    for side in (-1, 1):  # bird legs: hip, knee behind, foot
        poly([(side * 42, 640), (side * 92, 630), (side * 176, 742), (side * 128, 776)], HULL)
        poly([(side * 176, 742), (side * 128, 776), (side * 96, 902), (side * 142, 912)], SHADE)
        poly([(side * 70, 905), (side * 168, 905), (side * 196, 958), (side * 52, 958)], HULL)
    poly([(-78, 590), (78, 590), (60, 672), (-60, 672)], SHADE)  # pelvis
    poly([(-172, 388), (172, 388), (132, 604), (-132, 604)], HULL)  # body, wider at the top
    poly([(-132, 414), (132, 414), (108, 472), (-108, 472)], SHADE)
    for y in (512, 540, 568):
        poly([(-58, y), (58, y), (52, y + 12), (-52, y + 12)], SHADE)
    for side in (-1, 1):  # gun pods on the shoulders
        poly([(side * 172, 372), (side * 262, 392), (side * 262, 492), (side * 172, 476)], HULL)
        for y in (408, 448):
            poly([(side * 262, y), (side * 322, y + 4), (side * 322, y + 20), (side * 262, y + 24)], SHADE)
    poly([(-86, 318), (86, 318), (112, 392), (-112, 392)], HULL)  # the head, low and flat
    box(d, cx - 70, 344, cx + 70, 366, ACCENT)  # one visor
    box(d, cx - 58, 349, cx - 14, 360, PALE)
    box(d, cx + 46, 244, cx + 52, 318, EDGE)  # mast
    box(d, cx + 40, 236, cx + 58, 250, (232, 53, 44))


def main():
    rng = random.Random(5906)
    img = Image.new("RGB", (W * SCALE, H * SCALE))
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = min(1.0, y / 860)
        box(d, 0, y, W, y + 1, tuple(round(a + (b - a) * t) for a, b in zip(SKY_TOP, SKY_LOW)))
    towers(d, rng, H, 420, 700, (20, 50, 60), 0.06)
    towers(d, rng, H, 600, 820, (13, 30, 38), 0.10)

    glow = Image.new("RGB", img.size)
    ImageDraw.Draw(glow).ellipse(pts((510 - 130, 290), (510 + 130, 430)), fill=(30, 100, 96))
    glow = glow.filter(ImageFilter.GaussianBlur(40 * SCALE))
    img = Image.composite(Image.new("RGB", img.size, ACCENT), img, glow.convert("L").point(lambda v: v // 2))
    d = ImageDraw.Draw(img)
    machine(d, 510)
    towers(d, rng, H, 880, 970, (6, 12, 16), 0.04)
    img.resize((W, H), Image.LANCZOS).save(HERE / "title.png", optimize=True)


main()
