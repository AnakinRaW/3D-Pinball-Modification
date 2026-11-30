"""Traces the crown's outline out of the frame's picture and paints the board in the back of the diorama.

  python frame_body.py <out dir>          (system Python, after extract.py)

The crown's outline, in drawing millimetres (x, depth below the elevation's top), goes to crown.json for
scene.py, the board to backbox-circus.png.
"""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

PX = 6.0                    # pixels a millimetre in the layer images
X0 = -52.0                  # the drawing's x at the images' left edge
BAR = 58.5                  # mm below the elevation's top: the frame's top bar, where the crown stands
CIRCUS_MM = (185.2, 62.0)                   # the sign's plate: the casing's inside between the towers less 2.3 mm of red frame at each side
CIRCUS_FONTS = ("georgiab.ttf", "DejaVuSerif-Bold.ttf")     # a bold serif for its letters, the first one found


def main():
    out = sys.argv[1]
    a = np.array(Image.open(os.path.join(out, "backbox-frame.png")).convert("RGBA"))
    col = lambda x: int(round((x - X0) * PX))
    row = lambda d: int(round(d * PX))
    # the crown: every opaque pixel above the bar between the towers
    crown = a[: row(BAR), col(20.0): col(210.0), 3] > 20
    outline_l, outline_r = [], []
    for r in range(row(4.0), row(BAR) + 1, 3):
        xs = np.nonzero(crown[min(r, crown.shape[0] - 1)])[0]
        if len(xs):
            outline_l.append((round(xs.min() / PX + 20.0, 2), round(r / PX, 2)))
            outline_r.append((round(xs.max() / PX + 20.0, 2), round(r / PX, 2)))
    outline = outline_l + outline_r[::-1]
    json.dump({"outline": outline, "bar": BAR}, open(os.path.join(out, "crown.json"), "w"))
    print("crown outline", len(outline), "points")
    circus_board(out)


def circus_board(out):
    """The board in the back of the diorama's casing, after a photo of the kit's back: mottled terracotta wood, CIRCUS
    in widely spaced tan letters with a black shadow below them, gold scrollwork at the middle of the top edge and in
    the four corners, small leaves at the bottom edge, two thin lines with dots flanking the top scrollwork and a thin
    border. Written as backbox-circus.png, CIRCUS_MM in millimetres at PX pixels a millimetre."""
    import random
    from PIL import ImageFilter
    random.seed(7)
    w, h = round(CIRCUS_MM[0] * PX), round(CIRCUS_MM[1] * PX)
    img = Image.new("RGB", (w, h), "#a46b4c")
    # the paint's mottling: soft darker and lighter patches
    blots = Image.new("L", (w, h), 128)
    bd = ImageDraw.Draw(blots)
    for _ in range(900):
        x, y, r = random.randrange(w), random.randrange(h), random.randrange(round(2 * PX), round(9 * PX))
        bd.ellipse([x - r, y - r, x + r, y + r], fill=random.randrange(70, 190))
    blots = blots.filter(ImageFilter.GaussianBlur(round(3 * PX)))
    img = Image.composite(Image.new("RGB", (w, h), "#8a5238"), Image.new("RGB", (w, h), "#b97f5a"), blots)
    d = ImageDraw.Draw(img)
    gold, dark, line = "#cdb43c", "#1a110c", max(2, round(0.7 * PX))
    mm = lambda v: round(v * PX * 0.62)
    # the thin border and the two lines with their dots
    d.rectangle([mm(3), mm(3), w - mm(3), h - mm(3)], outline=dark, width=max(1, line // 2))
    for sx in (-1, 1):
        x0, x1 = w / 2 + sx * mm(22), w / 2 + sx * mm(52)
        y = mm(24)
        d.line([(x0, y), (x1, y)], fill=dark, width=max(1, line // 2))
        d.ellipse([x1 - mm(1), y - mm(1), x1 + mm(1), y + mm(1)], fill=dark)
        d.polygon([(x0 + sx * mm(2.5), y), (x0, y - mm(1.5)), (x0 - sx * mm(1), y), (x0, y + mm(1.5))], fill=dark)

    def spiral(cx, cy, r0, turns, start, direction, width):
        pts = []
        for k in range(60):
            a = math.radians(start + direction * 360 * turns * k / 59)
            r = r0 * (1 - 0.85 * k / 59)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
        d.line(pts, fill=gold, width=width, joint="curve")

    def leaf(cx, cy, length, width_, ang):
        a = math.radians(ang); ca, sa = math.cos(a), math.sin(a)
        pts = [(0, 0), (length * 0.5, -width_), (length, 0), (length * 0.5, width_)]
        d.polygon([(cx + x * ca - y * sa, cy + x * sa + y * ca) for x, y in pts], fill=gold)
    import math
    # the middle of the top edge: a diamond with a scroll to each side and leaves rising from it
    cx, cy = w // 2, mm(16)
    for sx in (-1, 1):
        spiral(cx + sx * mm(15), cy + mm(6), mm(8), 1.25, 90 + 90 * sx, -sx, line)
        spiral(cx + sx * mm(28), cy + mm(4), mm(5), 1.1, 90 - 90 * sx, sx, line)
        leaf(cx + sx * mm(5), cy - mm(1), mm(9), mm(2.2), -90 - sx * 40)
        leaf(cx + sx * mm(7), cy + mm(2), mm(8), mm(2), -90 - sx * 70)
    d.polygon([(cx, cy - mm(6)), (cx + mm(3.5), cy), (cx, cy + mm(7)), (cx - mm(3.5), cy)], fill=gold)
    # the corners: a scroll, a leaf along each edge
    for sx, sy in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
        ox = mm(10) if sx > 0 else w - mm(10)
        oy = mm(10) if sy > 0 else h - mm(10)
        spiral(ox, oy, mm(5), 1.3, 45 if sx * sy > 0 else 135, sx * sy, line)
        leaf(ox, oy, mm(14), mm(2.4), 0 if sx > 0 else 180)
        leaf(ox, oy, mm(14), mm(2.4), 90 * sy)
    # the middle of the bottom edge: three small leaves
    for k in (-1, 0, 1):
        leaf(w // 2 + k * mm(9), h - mm(11), mm(8), mm(2.2), -90 + k * 28)
    font = None
    for name in CIRCUS_FONTS:
        try:
            font = ImageFont.truetype(name, round(h * 0.46)); break
        except OSError:
            continue
    font = font or ImageFont.load_default()
    # the letters, spaced out over the board, each with a black shadow below it
    for k, ch in enumerate("CIRCUS"):
        x = w / 2 + (k - 2.5) * w * 0.125
        y = h * 0.52
        d.text((x + mm(0.5), y + mm(1.6)), ch, fill=dark, font=font, anchor="mm")
        d.text((x, y), ch, fill="#dcc8a0", font=font, anchor="mm", stroke_width=max(1, line // 2), stroke_fill=dark)
    img.save(os.path.join(out, "backbox-circus.png"))


if __name__ == "__main__":
    main()
