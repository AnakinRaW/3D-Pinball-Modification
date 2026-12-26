"""SVG drawing of perfboard parts as they look from above, at the size the inventory gives.

Every function takes hole centers in drawing units and returns SVG elements as strings. `S` is the
scale, drawing units per millimeter. Bodies use the inventory's maximum sizes, so what fits on the
drawing fits on the board.
"""
import math
from inventory import PARTS, bands, BAND_COLOR, PITCH

SILVER, SILVER_EDGE = "#c9ccd1", "#8a8f96"
TIN, TIN_EDGE = "#d5d9de", "#9aa0a8"
PAD, PAD_EDGE, HOLE = "#e9dcb4", "#b8963a", "#ffffff"


def _len(a, b):
    return math.hypot(b[0] - a[0], b[1] - a[1])


def _rot(a, b):
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def text(x, y, s, size=10.5, weight="700", fill="#1a1a1a", anchor="middle", fig=None, rotate=None):
    df = f' data-fig="{fig}"' if fig else ""
    tr = f' transform="rotate({rotate:.1f} {x:.1f} {y:.1f})"' if rotate else ""
    s = str(s).replace("<", "&lt;")                              # edge pads on the left are named C<
    return (f'<text x="{x:.1f}" y="{y + size * 0.36:.1f}" text-anchor="{anchor}" '
            f'font-size="{size}" font-weight="{weight}" fill="{fill}"{df}{tr}>{s}</text>')


# ---- the board ------------------------------------------------------------------------------
def hole(x, y, S):
    return [f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{0.9 * S:.1f}" fill="{PAD}" stroke="{PAD_EDGE}" '
            f'stroke-width="1.2"/>',
            f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{0.35 * S:.1f}" fill="{HOLE}"/>']


def edge_pad(x, y, S, along_x=False):
    """An edge pad: an oval pad, its long side pointing to the board edge it sits at."""
    w, h = (1.5 * S, 3.0 * S) if not along_x else (3.0 * S, 1.5 * S)
    return [f'<rect x="{x - w / 2:.1f}" y="{y - h / 2:.1f}" width="{w:.1f}" height="{h:.1f}" '
            f'rx="{min(w, h) / 2:.1f}" fill="{PAD}" stroke="{PAD_EDGE}" stroke-width="1.2"/>']


def lead_dot(x, y, S, fill, edge=None):
    rim = f' stroke="{edge}" stroke-width="1.5"' if edge else ""
    return [f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{0.75 * S:.1f}" fill="{fill}"{rim}/>']


# ---- connections ----------------------------------------------------------------------------
def tin(a, b, S):
    """Solder between two neighboring pads."""
    L, ang = _len(a, b), _rot(a, b)
    cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    return [f'<rect x="{cx - L / 2 - 0.6 * S:.1f}" y="{cy - 0.7 * S:.1f}" width="{L + 1.2 * S:.1f}" '
            f'height="{1.4 * S:.1f}" rx="{0.7 * S:.1f}" fill="{TIN}" stroke="{TIN_EDGE}" '
            f'stroke-width="1" transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"/>']


def bare(a, b, S, thick=False):
    """Uninsulated wire flat along a row, soldered in every hole on the way. thick draws the
    heavier wire, twice the width of the default."""
    k = 2.0 if thick else 1.0
    return [f'<line x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{b[0]:.1f}" y2="{b[1]:.1f}" '
            f'stroke="{SILVER_EDGE}" stroke-width="{0.75 * S * k:.1f}" stroke-linecap="round"/>',
            f'<line x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{b[0]:.1f}" y2="{b[1]:.1f}" '
            f'stroke="{SILVER}" stroke-width="{0.45 * S * k:.1f}" stroke-linecap="round"/>']


def link(a, b, S):
    """Uninsulated wire through two holes, lifted clear of what lies between."""
    out = bare(a, b, S)
    out += [f'<circle cx="{p[0]:.1f}" cy="{p[1]:.1f}" r="{0.45 * S:.1f}" fill="{SILVER}" '
            f'stroke="{SILVER_EDGE}" stroke-width="1"/>' for p in (a, b)]
    return out


def insulated(points, S, color):
    """Insulated wire along a polyline, soldered at its two ends only."""
    d = " ".join(f"{'M' if i == 0 else 'L'} {x:.1f} {y:.1f}" for i, (x, y) in enumerate(points))
    return [f'<path d="{d}" fill="none" stroke="#333333" stroke-width="{1.1 * S:.1f}" '
            'stroke-linecap="round" stroke-linejoin="round"/>',
            f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{0.7 * S:.1f}" '
            'stroke-linecap="round" stroke-linejoin="round"/>']


# ---- parts ----------------------------------------------------------------------------------
def _axial_body(a, b, S, length, dia, fill, rx_frac=0.35):
    L, ang = _len(a, b), _rot(a, b)
    cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    out = [f'<line x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{b[0]:.1f}" y2="{b[1]:.1f}" '
           f'stroke="{SILVER_EDGE}" stroke-width="{0.55 * S:.1f}"/>']
    bl, bd = length * S, dia * S
    tr = f' transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"'
    out.append(f'<rect x="{cx - bl / 2:.1f}" y="{cy - bd / 2:.1f}" width="{bl:.1f}" '
               f'height="{bd:.1f}" rx="{bd * rx_frac:.1f}" fill="{fill}" stroke="#4d4d4d" '
               f'stroke-width="1"{tr}/>')
    return out, (cx, cy, bl, bd, tr)


def resistor(a, b, S, ohms, standing=False):
    """Carbon film resistor: beige body with its four color bands."""
    p = PARTS["resistor"]
    if standing:
        return _standing_resistor(a, b, S, p["body_d"][1], p["color"], bands(ohms))
    out, (cx, cy, bl, bd, tr) = _axial_body(a, b, S, p["body_l"][1], p["body_d"][1], p["color"])
    bw = 0.55 * S
    xs = [cx - bl / 2 + bl * f for f in (0.20, 0.33, 0.46, 0.80)]
    for x, c in zip(xs, bands(ohms)):
        out.append(f'<rect x="{x - bw / 2:.1f}" y="{cy - bd / 2:.1f}" width="{bw:.1f}" '
                   f'height="{bd:.1f}" fill="{BAND_COLOR[c]}"{tr}/>')
    return out


def _standing_resistor(a, b, S, dia, fill, rings):
    """A resistor stood upright over lead a, its other lead bent back down into b. The body
    shows its four color bands, read from left to right whichever way the lead bends, and the
    bent lead is drawn as the wire it is, with its solder joint in b."""
    r = dia / 2 * S
    out = bare(a, b, S)
    out.append(f'<circle cx="{b[0]:.1f}" cy="{b[1]:.1f}" r="{0.45 * S:.1f}" fill="{SILVER}" '
               f'stroke="{SILVER_EDGE}" stroke-width="1"/>')
    out.append(f'<circle cx="{a[0]:.1f}" cy="{a[1]:.1f}" r="{r:.1f}" fill="{fill}"/>')
    # the bands upright, the first on the left, each as long as the chord at its outer edge, so
    # it stays inside the body
    bw = 0.32 * S
    for f, c in zip((-0.58, -0.22, 0.14, 0.6), rings):
        edge = abs(f) * r + bw / 2
        half = math.sqrt(max(r * r - edge * edge, 0))
        out.append(f'<rect x="{a[0] + f * r - bw / 2:.1f}" y="{a[1] - half:.1f}" '
                   f'width="{bw:.1f}" height="{2 * half:.1f}" fill="{BAND_COLOR[c]}"/>')
    out.append(f'<circle cx="{a[0]:.1f}" cy="{a[1]:.1f}" r="{r:.1f}" fill="none" stroke="#333333" '
               'stroke-width="1.6"/>')
    return out


def diode(k, a, S, standing=False):
    """DO-41: black body, gray band at the cathode end. Standing, the body stands over the
    cathode's hole and the anode's lead bends back down into the other."""
    p = PARTS["diode_do41"]
    if standing:
        r = p["body_d"][1] / 2 * S
        out = bare(k, a, S)
        out.append(f'<circle cx="{a[0]:.1f}" cy="{a[1]:.1f}" r="{0.45 * S:.1f}" fill="{SILVER}" '
                   f'stroke="{SILVER_EDGE}" stroke-width="1"/>')
        out.append(f'<circle cx="{k[0]:.1f}" cy="{k[1]:.1f}" r="{r:.1f}" fill="{p["color"]}" '
                   'stroke="#4d4d4d" stroke-width="1"/>')
        return out
    out, (cx, cy, bl, bd, tr) = _axial_body(k, a, S, p["body_l"][1], p["body_d"][1], p["color"], 0.2)
    bw = 0.9 * S
    out.append(f'<rect x="{cx - bl / 2 + 0.5 * S:.1f}" y="{cy - bd / 2:.1f}" width="{bw:.1f}" '
               f'height="{bd:.1f}" fill="{p["band"]}"{tr}/>')
    return out


def ceramic(a, b, S, key="ceramic_k15"):
    """Radial ceramic, its epoxy disc between the leads: the black Vishay K or the blue TDK FG."""
    p = PARTS[key]
    L, ang = _len(a, b), _rot(a, b)
    cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    w, t = p["body_w"][1] * S, p["body_t"][1] * S
    return [f'<line x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{b[0]:.1f}" y2="{b[1]:.1f}" '
            f'stroke="{SILVER_EDGE}" stroke-width="{0.5 * S:.1f}"/>',
            f'<rect x="{cx - w / 2:.1f}" y="{cy - t / 2:.1f}" width="{w:.1f}" height="{t:.1f}" '
            f'rx="{t / 2:.1f}" fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1" '
            f'transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"/>']


def electrolytic(plus, minus, S, key="electrolytic_esl_c3"):
    """Radial electrolytic standing, seen from above: its sleeve, a light stripe over the minus
    lead. key names the part in the inventory: the KEMET ESL 5 x 11 or the Rubycon ZLH 8 x 20."""
    p = PARTS[key]
    cx, cy = (plus[0] + minus[0]) / 2, (plus[1] + minus[1]) / 2
    r = p["body_d"][1] / 2 * S
    ang = _rot(plus, minus)
    out = [f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{r:.1f}" fill="{p["color"]}" stroke="#4d4d4d" '
           'stroke-width="1"/>']
    # the stripe: a band of the can toward the minus lead, drawn toward +x and turned with the
    # leads by the transform
    x0 = cx + r * 0.45
    out.append(f'<path d="M {x0:.1f} {cy - r * 0.89:.1f} A {r:.1f} {r:.1f} 0 0 1 {x0:.1f} '
               f'{cy + r * 0.89:.1f} Z" fill="{p["stripe"]}" '
               f'transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"/>')
    out.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{r * 0.55:.1f}" fill="none" '
               f'stroke="#6b6b6b" stroke-width="1"/>')
    return out


def fuse_holder(a, b, S, key="fuse_holder_5x20"):
    """A 5 x 20 mm fuse holder seen from above, its pins at a and b: the black base, a metal clip
    at each end and the glass fuse with its two caps lying in them."""
    p = PARTS[key]
    cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    ang = _rot(a, b)
    L, W = p["body_l"][1] * S, p["body_w"][1] * S
    tr = f' transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"'
    out = [f'<rect x="{cx - L / 2:.1f}" y="{cy - W / 2:.1f}" width="{L:.1f}" height="{W:.1f}" '
           f'rx="{0.8 * S:.1f}" fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"{tr}/>']
    clip_l, clip_w = 4.0 * S, 7.0 * S                  # the two clips, at the ends of the base
    for sx in (-1, 1):
        x = cx + sx * (L / 2 - 0.8 * S) - (clip_l if sx > 0 else 0)
        out.append(f'<rect x="{x:.1f}" y="{cy - clip_w / 2:.1f}" width="{clip_l:.1f}" '
                   f'height="{clip_w:.1f}" rx="{0.6 * S:.1f}" fill="#c9ccd1" stroke="#7a7f87" '
                   f'stroke-width="1"{tr}/>')
    tube_l, tube_d, cap = 20.0 * S, 5.0 * S, 5.0 * S   # the fuse: glass between two metal caps
    out.append(f'<rect x="{cx - tube_l / 2:.1f}" y="{cy - tube_d / 2:.1f}" width="{tube_l:.1f}" '
               f'height="{tube_d:.1f}" rx="{0.5 * S:.1f}" fill="#dff1f7" stroke="#8fb3c0" '
               f'stroke-width="1"{tr}/>')
    for sx in (-1, 1):
        x = cx + sx * tube_l / 2 - (cap if sx > 0 else 0)
        out.append(f'<rect x="{x:.1f}" y="{cy - tube_d / 2:.1f}" width="{cap:.1f}" '
                   f'height="{tube_d:.1f}" rx="{0.5 * S:.1f}" fill="#b8bcc2" stroke="#7a7f87" '
                   f'stroke-width="1"{tr}/>')
    out.append(f'<line x1="{cx - tube_l / 2 + cap:.1f}" y1="{cy:.1f}" x2="{cx + tube_l / 2 - cap:.1f}" '
               f'y2="{cy:.1f}" stroke="#7a7f87" stroke-width="1"{tr}/>')   # the fuse wire
    return out


def to220(leads, S, tab_side):
    """TO-220 standing: black body over the three leads, metal tab behind them.

    leads are pin 1, 2, 3 in a straight row. tab_side is +1 or -1: which side of the row the
    tab sits on, as the normal to the row turned counterclockwise from pin 1 toward pin 3."""
    p = PARTS["to220"]
    a, c = leads[0], leads[2]
    ang = _rot(a, c)
    cx, cy = leads[1]
    e = p["body_e"][1] * S
    back = p["lead_to_back"][1] * S
    front = (p["body_a"][1] - p["lead_to_back"][0]) * S
    tab = 1.4 * S
    tr = f' transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"'
    if tab_side > 0:
        y0, y1 = cy - back, cy + front
        ty = y0
    else:
        y0, y1 = cy - front, cy + back
        ty = y1 - tab
    return [f'<rect x="{cx - e / 2:.1f}" y="{y0:.1f}" width="{e:.1f}" height="{y1 - y0:.1f}" '
            f'fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"{tr}/>',
            f'<rect x="{cx - e / 2:.1f}" y="{ty:.1f}" width="{e:.1f}" height="{tab:.1f}" '
            f'fill="{p["tab"]}" stroke="#8a8f96" stroke-width="1"{tr}/>']


def to92(leads, S, key, flat_side):
    """TO-92 standing on three leads in a row: a black D, its flat face on one side of the row.

    flat_side is +1 or -1, the side of the row the flat face looks to, as the normal turned
    counterclockwise from pin 1 toward pin 3."""
    p = PARTS[key]
    a, c = leads[0], leads[2]
    ang = _rot(a, c)
    cx, cy = leads[1]
    w = p["body_a"][1] * S
    t = p["body_c"][1] * S
    r = w / 2
    tr = f' transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"'
    # the flat face along the leads' row, the round back an arc of the body's width
    yf = cy - flat_side * t / 2
    yb = cy + flat_side * t / 2
    sweep = 1 if flat_side > 0 else 0
    d_ = (f"M {cx - w / 2:.1f} {yf:.1f} L {cx + w / 2:.1f} {yf:.1f} "
          f"A {r:.1f} {abs(yb - yf):.1f} 0 0 {sweep} {cx - w / 2:.1f} {yf:.1f} Z")
    return [f'<path d="{d_}" fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"{tr}/>']


def header(pins, S, female=False):
    """Pin header or socket: black insulator, a pin or a socket opening per position."""
    key = "header_female" if female else "header_male"
    p = PARTS[key]
    xs = [x for x, _ in pins]
    ys = [y for _, y in pins]
    w = p["body_w"][1] * S
    out = [f'<rect x="{min(xs) - w / 2:.1f}" y="{min(ys) - w / 2:.1f}" '
           f'width="{max(xs) - min(xs) + w:.1f}" height="{max(ys) - min(ys) + w:.1f}" '
           f'rx="2" fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"/>']
    for x, y in pins:
        s = (0.64 if not female else 1.0) * S
        fill = "#d9b54a" if not female else "#3a3a3a"
        out.append(f'<rect x="{x - s / 2:.1f}" y="{y - s / 2:.1f}" width="{s:.1f}" '
                   f'height="{s:.1f}" fill="{fill}"/>')
    return out


def box_header(pins, S, key):
    """Box header: black shroud with its opening, the key slot on the odd row's side, a pin per
    position and the pin-1 triangle on the shroud."""
    p = PARTS[key]
    xs = [x for x, _ in pins]
    ys = [y for _, y in pins]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    horiz = max(xs) - min(xs) > max(ys) - min(ys)
    L, W = p["body_l"][1] * S, p["body_w"][1] * S
    il, iw = p["inner_l"] * S, p["inner_w"] * S
    kw = p["key_w"] * S
    w, h = (L, W) if horiz else (W, L)
    iw_, ih_ = (il, iw) if horiz else (iw, il)
    out = [f'<rect x="{cx - w / 2:.1f}" y="{cy - h / 2:.1f}" width="{w:.1f}" height="{h:.1f}" '
           f'rx="2" fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"/>',
           f'<rect x="{cx - iw_ / 2:.1f}" y="{cy - ih_ / 2:.1f}" width="{iw_:.1f}" '
           f'height="{ih_:.1f}" fill="#3a3a3a"/>']
    # the key slot cuts the wall on the odd row's side, in the middle of the long side
    ox, oy = pins[0][0] - pins[1][0], pins[0][1] - pins[1][1]
    wall = (W - iw) / 2
    if horiz:
        y = cy + (h / 2 - wall if oy > 0 else -h / 2)
        out.append(f'<rect x="{cx - kw / 2:.1f}" y="{y:.1f}" width="{kw:.1f}" '
                   f'height="{wall:.1f}" fill="#3a3a3a"/>')
    else:
        x = cx + (w / 2 - wall if ox > 0 else -w / 2)
        out.append(f'<rect x="{x:.1f}" y="{cy - kw / 2:.1f}" width="{wall:.1f}" '
                   f'height="{kw:.1f}" fill="#3a3a3a"/>')
    s = p["pin"][1] * S
    for x, y in pins:
        out.append(f'<rect x="{x - s / 2:.1f}" y="{y - s / 2:.1f}" width="{s:.1f}" '
                   f'height="{s:.1f}" fill="#d9b54a"/>')
    # the pin-1 triangle, on the wall beside pin 1
    x1, y1 = pins[0]
    t = 1.2 * S
    if horiz:
        ty = cy + (h / 2 - wall / 2 if oy > 0 else -h / 2 + wall / 2)
        pts = f"{x1 - t:.1f},{ty - t / 2:.1f} {x1 + t:.1f},{ty - t / 2:.1f} {x1:.1f},{ty + t / 2:.1f}"
    else:
        tx = cx + (w / 2 - wall / 2 if ox > 0 else -w / 2 + wall / 2)
        pts = f"{tx - t / 2:.1f},{y1 - t:.1f} {tx - t / 2:.1f},{y1 + t:.1f} {tx + t / 2:.1f},{y1:.1f}"
    out.append(f'<polygon points="{pts}" fill="#ffffff"/>')
    return out


def xh(pins, S, front):
    """JST XH header: a white shroud around the posts, its back wall thin, its front wall thick
    with the latch window in the middle, and a post per position.

    front is the unit vector from the post row toward the latch's face."""
    p = PARTS["jst_xh"]
    xs = [x for x, _ in pins]
    ys = [y for _, y in pins]
    n = len(pins)
    horiz = max(xs) - min(xs) >= max(ys) - min(ys)
    length = (p["pitch"] * (n - 1) + 2 * p["end"]) * S
    back, fr = p["back"] * S, p["front"] * S
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    fx, fy = front
    wall = 0.6 * S
    if horiz:
        lo, hi = (back, fr) if fy > 0 else (fr, back)
        x0, y0, x1, y1 = cx - length / 2, cy - lo, cx + length / 2, cy + hi
    else:
        lo, hi = (back, fr) if fx > 0 else (fr, back)
        x0, y0, x1, y1 = cx - lo, cy - length / 2, cx + hi, cy + length / 2
    out = [f'<rect x="{x0:.1f}" y="{y0:.1f}" width="{x1 - x0:.1f}" height="{y1 - y0:.1f}" rx="1.5" '
           f'fill="{p["color"]}" stroke="#8a8270" stroke-width="1"/>']
    # the opening the housing goes into, between the thin back wall and the thick latch wall
    latch = 1.4 * S
    ix0, iy0, ix1, iy1 = x0 + wall, y0 + wall, x1 - wall, y1 - wall
    if horiz:
        if fy > 0:
            iy1 = y1 - latch
        else:
            iy0 = y0 + latch
    elif fx > 0:
        ix1 = x1 - latch
    else:
        ix0 = x0 + latch
    out.append(f'<rect x="{ix0:.1f}" y="{iy0:.1f}" width="{ix1 - ix0:.1f}" '
               f'height="{iy1 - iy0:.1f}" fill="#c9c1ad"/>')
    # the latch window in the middle of the front wall
    lw = 1.6 * S
    if horiz:
        ly = y1 - latch + 0.3 * S if fy > 0 else y0 + 0.3 * S
        out.append(f'<rect x="{cx - lw / 2:.1f}" y="{ly:.1f}" width="{lw:.1f}" '
                   f'height="{latch - 0.6 * S:.1f}" fill="#8a8270"/>')
    else:
        lx = x1 - latch + 0.3 * S if fx > 0 else x0 + 0.3 * S
        out.append(f'<rect x="{lx:.1f}" y="{cy - lw / 2:.1f}" width="{latch - 0.6 * S:.1f}" '
                   f'height="{lw:.1f}" fill="#8a8270"/>')
    s = p["pin"][1] * S
    for x, y in pins:
        out.append(f'<rect x="{x - s / 2:.1f}" y="{y - s / 2:.1f}" width="{s:.1f}" '
                   f'height="{s:.1f}" fill="#d9b54a"/>')
    return out


def terminal(pins, S, entry):
    """Screw terminal: blue body, a screw over each pin, wire entry on the side `entry` names.

    entry is the unit vector from the pin row toward the wire openings."""
    p = PARTS["terminal_5mm"]
    xs = [x for x, _ in pins]
    ys = [y for _, y in pins]
    n = len(pins)
    horiz = max(xs) - min(xs) >= max(ys) - min(ys)
    length = p["pitch"] * n * S
    depth = p["body_depth"][1] * S
    back = p["pins_from_back"] * S
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    ex, ey = entry
    if horiz:
        x0, x1 = cx - length / 2, cx + length / 2
        y0 = cy - back if ey > 0 else cy - (depth - back)
        y1 = y0 + depth
    else:
        y0, y1 = cy - length / 2, cy + length / 2
        x0 = cx - back if ex > 0 else cx - (depth - back)
        x1 = x0 + depth
    out = [f'<rect x="{x0:.1f}" y="{y0:.1f}" width="{x1 - x0:.1f}" height="{y1 - y0:.1f}" rx="2" '
           f'fill="{p["color"]}" stroke="#1f4e95" stroke-width="1.2"/>']
    for x, y in pins:
        out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{1.6 * S:.1f}" fill="{SILVER}" '
                   f'stroke="{SILVER_EDGE}" stroke-width="1"/>')
        out.append(f'<line x1="{x - 1.1 * S:.1f}" y1="{y:.1f}" x2="{x + 1.1 * S:.1f}" y2="{y:.1f}" '
                   f'stroke="#6b6b6b" stroke-width="{0.3 * S:.1f}"/>')
    return out


def dip(pins, S, body_l, body_w, color="#1a1a1a"):
    """DIP IC from above: body over two rows, notch at the pin 1 end. The pin numbers on the
    body mark pin 1, so it carries no dot.

    pins are the pin centers in pin order 1..n, counterclockwise as the package numbers them."""
    n = len(pins)
    xs = [x for x, _ in pins]
    ys = [y for _, y in pins]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    p1, pn = pins[0], pins[n // 2 - 1]
    horiz = abs(pn[0] - p1[0]) > abs(pn[1] - p1[1])       # rows run along x
    L, Wd = body_l * S, body_w * S
    w, h = (L, Wd) if horiz else (Wd, L)
    out = [f'<rect x="{cx - w / 2:.1f}" y="{cy - h / 2:.1f}" width="{w:.1f}" height="{h:.1f}" '
           f'rx="2" fill="{color}" stroke="#4d4d4d" stroke-width="1"/>']
    # notch: a half circle on the end where pin 1 sits
    if horiz:
        ex = cx - w / 2 if p1[0] < cx else cx + w / 2
        out.append(f'<circle cx="{ex:.1f}" cy="{cy:.1f}" r="{0.6 * S:.1f}" fill="#3a3a3a"/>')
    else:
        ey = cy - h / 2 if p1[1] < cy else cy + h / 2
        out.append(f'<circle cx="{cx:.1f}" cy="{ey:.1f}" r="{0.6 * S:.1f}" fill="#3a3a3a"/>')
    return out


def module(x0, y0, x1, y1, color, pins, S, edge="#1f1f1f", holes=()):
    """A breakout board seen from above as a daughter board: its PCB outline, the header pins
    it stands on and its mounting holes."""
    out = [f'<rect x="{x0:.1f}" y="{y0:.1f}" width="{x1 - x0:.1f}" height="{y1 - y0:.1f}" rx="3" '
           f'fill="{color}" stroke="{edge}" stroke-width="1.2" fill-opacity="0.92"/>']
    for x, y in pins:
        out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{0.8 * S:.1f}" fill="#d9b54a" '
                   'stroke="#8a6d0b" stroke-width="1"/>')
    for x, y, d in holes:
        out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{d / 2 * S:.1f}" fill="#f8f4ee" '
                   'stroke="#8a6d0b" stroke-width="1"/>')
    return out


def side_looker(a, b, S, key, facing):
    """Side-looking LED or phototransistor standing on its two leads, seen from above.

    The body is a thin block across the line a-b; `facing` (+1 or -1) is the side of that line
    its lens looks to, as the normal turned counterclockwise from a toward b."""
    p = PARTS[key]
    ang = _rot(a, b)
    cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    w = p["body_w"][1] * S
    t = p["body_t"][1] * S
    off = p.get("lead_offset_to_lens")
    # the leads sit on the body's center line unless the sheet places them off it
    shift = 0.0 if off is None else (t / 2 - off * S)
    y0 = cy - t / 2 - facing * shift
    tr = f' transform="rotate({ang:.1f} {cx:.1f} {cy:.1f})"'
    lens_y = y0 if facing > 0 else y0 + t
    return [f'<rect x="{cx - w / 2:.1f}" y="{y0:.1f}" width="{w:.1f}" height="{t:.1f}" rx="1.5" '
            f'fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"{tr}/>',
            f'<ellipse cx="{cx:.1f}" cy="{lens_y:.1f}" rx="{p["lens_d"] / 2 * S:.1f}" '
            f'ry="{0.35 * S:.1f}" fill="#9ad0ef" stroke="#4d4d4d" stroke-width="1"{tr}/>']


def rows_side_by_side(pins, key):
    """True where the QRE1113's two rows of leads stand left and right of its body on the drawing.
    Pins 1 and 4 leave one long side of the body and pins 2 and 3 the other, Case 100AQ, so the
    body's long side then stands upright."""
    if PARTS[key]["kind"] != "reflective":
        return False
    (x1, y1), (x2, y2), (x3, y3), (x4, y4) = pins
    return abs(x2 + x3 - x1 - x4) > abs(y2 + y3 - y1 - y4)


def reflective_pose(pins, key):
    """The center of a reflective sensor's body over its four holes and the degrees it is turned by.

    The QRE1113's body lies where its straight leads miss the holes by the least. Holes at the
    corners of a rectangle leave it straight, and a lead that reaches a hole farther than its
    neighbor turns it. A positive angle turns from x toward y."""
    p = PARTS[key]
    xs = [x for x, _ in pins]
    ys = [y for _, y in pins]
    if p["kind"] != "reflective":
        return (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, 0.0
    cx, cy = sum(xs) / 4, sum(ys) / 4
    (x1, y1), (x2, y2), (x3, y3), (x4, y4) = pins
    # half the way between the two rows of leads, and half the way between two leads of one row
    row, lead = sum(p["span_outer"]) / 4, p["pitch_same_side"] / 2
    if rows_side_by_side(pins, key):
        row, lead = math.copysign(row, x1 + x4 - x2 - x3), math.copysign(lead, y1 + y2 - y3 - y4)
        leads = [(row, lead), (-row, lead), (-row, -lead), (row, -lead)]
    else:
        row, lead = math.copysign(row, y1 + y4 - y2 - y3), math.copysign(lead, x1 + x2 - x3 - x4)
        leads = [(lead, row), (lead, -row), (-lead, -row), (-lead, row)]
    turn = sum(a * (y - cy) - b * (x - cx) for (a, b), (x, y) in zip(leads, pins))
    keep = sum(a * (x - cx) + b * (y - cy) for (a, b), (x, y) in zip(leads, pins))
    angle = math.degrees(math.atan2(turn, keep))
    return cx, cy, angle if abs(angle) > 0.05 else 0.0


def reflective(pins, S, key):
    """Reflective sensor looking up from the board: dark body, its two lenses and the mark at pin 1.

    One lens lies between the anode and the cathode, the LED's, and the other between the collector
    and the emitter, the phototransistor's. The LED's is drawn lighter. The QRE1113 is drawn at the
    angle its holes give it."""
    p = PARTS[key]
    cx, cy, angle = reflective_pose(pins, key)
    (x1, y1), (x2, y2), (x3, y3), (x4, y4) = pins
    # pins 1 and 2 share a lens, and so do 3 and 4. The unit vectors run along a lens toward pin 1
    # and across the lenses toward the one of pins 1 and 2
    ax, ay = x1 + x4 - x2 - x3, y1 + y4 - y2 - y3
    level = abs(ax) > abs(ay)
    if level:
        ux, uy, vx, vy = math.copysign(1, ax), 0, 0, math.copysign(1, y1 + y2 - y3 - y4)
    else:
        ux, uy, vx, vy = 0, math.copysign(1, ay), math.copysign(1, x1 + x2 - x3 - x4), 0
    # the QRE1113's body is longer across its lenses, the OPB608A's along them
    qre = p["kind"] == "reflective"
    along, across = (p["body_a"][1], p["body_b"][1]) if qre else (p["body_b"][1], p["body_a"][1])

    def box(x, y, along, across, r, style):
        w, h = (along * S, across * S) if level else (across * S, along * S)
        return (f'<rect x="{x - w / 2:.1f}" y="{y - h / 2:.1f}" width="{w:.1f}" height="{h:.1f}" '
                f'rx="{r:.1f}" {style}/>')

    out = [box(cx, cy, along, across, 1, f'fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"')]
    led_first = p["pinout"][0] in ("anode", "cathode")
    for side, led in ((1, led_first), (-1, not led_first)):
        k = side * p["lens_pitch"] / 2 * S
        style = ('fill="#b9a7d6" stroke="#efe9f8"' if led else 'fill="#4a5563" stroke="#a9b3bf"')
        out.append(box(cx + k * vx, cy + k * vy, *p["lens"], p["lens_r"] * S,
                       style + ' stroke-width="1"'))
    # the corner at pin 1 is chamfered
    kx = cx + (ux * along + vx * across) / 2 * S
    ky = cy + (uy * along + vy * across) / 2 * S
    c = 0.5 * S
    out.append(f'<path d="M{kx:.1f} {ky:.1f}L{kx - ux * c:.1f} {ky - uy * c:.1f}'
               f'L{kx - vx * c:.1f} {ky - vy * c:.1f}Z" fill="#ffffff" stroke="#4d4d4d" '
               'stroke-width="1"/>')
    if angle:
        turned = f' transform="rotate({angle:.1f} {cx:.1f} {cy:.1f})"/>'
        out = [e.replace("/>", turned) for e in out]
    return out


def breakout(key, ox, oy, S, rot=0, labels=True):
    """A breakout board from the inventory, its corner at (ox, oy), turned by rot (0, 90, 180,
    270 degrees, clockwise). Returns the elements and the drawing position of every pin."""
    from inventory import MODULES
    m = MODULES[key]
    L, Wd = m["size"]

    def place(x, y):
        if rot == 0:
            return ox + x * S, oy + y * S
        if rot == 90:
            return ox + (Wd - y) * S, oy + x * S
        if rot == 180:
            return ox + (L - x) * S, oy + (Wd - y) * S
        return ox + y * S, oy + (L - x) * S
    corners = [place(0, 0), place(L, Wd)]
    x0, x1 = sorted(c[0] for c in corners)
    y0, y1 = sorted(c[1] for c in corners)
    pins = [(place(x, y), n) for x, y, n in m["pins"]]
    out = module(x0, y0, x1, y1, m["color"], [p for p, _ in pins], S)
    if labels:
        mx, my = (x0 + x1) / 2, (y0 + y1) / 2
        for (x, y), n in pins:
            # the name sits beside the pin, across its row and toward the board's middle
            # a row runs along x where a neighbor of the same row sits one pitch away
            row_runs_x = any(abs(q[1] - y) < 0.5 and 0.5 < abs(q[0] - x) < 1.5 * PITCH * S
                             for q, _ in pins)
            if row_runs_x:
                tx, ty = x, y + (1.6 * S if y < my else -1.6 * S)
                anchor = "middle"
            else:
                tx, ty = x + (1.6 * S if x < mx else -1.6 * S), y
                anchor = "start" if x < mx else "end"
            out.append(text(tx, ty, n, size=max(6.0, 0.9 * S), weight="400", fill="#ffffff",
                            anchor=anchor))
    return out, pins


def dip_part(key, pin1, S, along=(1, 0)):
    """A DIP IC from the inventory with pin 1 at the hole `pin1`; its pins run along `along`
    and the second row lies to the left of that direction, three holes away, so the pins count
    counterclockwise seen from above as the package numbers them."""
    p = PARTS[key]
    n = p["pins"]
    half = n // 2
    ax, ay = along
    rx, ry = ay, -ax              # left of the run direction, in screen coordinates (y down)
    step = PITCH * S
    row = 3 * step                # 7.62 mm between the rows
    pins = [(pin1[0] + ax * step * i, pin1[1] + ay * step * i) for i in range(half)]
    pins += [(pin1[0] + ax * step * (half - 1 - i) + rx * row,
              pin1[1] + ay * step * (half - 1 - i) + ry * row) for i in range(half)]
    return dip(pins, S, p["body_l"][1], p["body_w"][1], p["color"]), pins


def header_90(pins, S, out_dir):
    """Right-angle pin header seen from above: the bent tails from the holes, the insulator,
    and the mating pins reaching off the board. out_dir is the unit vector the pins point to."""
    p = PARTS["header_male_90"]
    ox, oy = out_dir
    face = p["row_to_face"][1] * S            # hole row to the insulator's front face
    thick = p["body_w"][1] * S
    tip = face + p["pin_out"][1] * S
    pin = p["pin"][1] * S
    out = []
    for x, y in pins:
        out.append(f'<line x1="{x:.1f}" y1="{y:.1f}" x2="{x + ox * tip:.1f}" y2="{y + oy * tip:.1f}" '
                   f'stroke="#d9b54a" stroke-width="{pin:.1f}"/>')
    xs = [x for x, _ in pins]
    ys = [y for _, y in pins]
    half = PITCH * S / 2
    if ox != 0:      # pins point along x, the row runs along y
        # the insulator spans from its back face to its front face, `face` out from the holes
        xa = min(xs) + face - thick if ox > 0 else min(xs) - face
        out.append(f'<rect x="{xa:.1f}" y="{min(ys) - half:.1f}" '
                   f'width="{thick:.1f}" height="{max(ys) - min(ys) + 2 * half:.1f}" rx="2" '
                   f'fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"/>')
    else:
        ya = min(ys) + face - thick if oy > 0 else min(ys) - face
        out.append(f'<rect x="{min(xs) - half:.1f}" y="{ya:.1f}" '
                   f'width="{max(xs) - min(xs) + 2 * half:.1f}" height="{thick:.1f}" rx="2" '
                   f'fill="{p["color"]}" stroke="#4d4d4d" stroke-width="1"/>')
    return out
