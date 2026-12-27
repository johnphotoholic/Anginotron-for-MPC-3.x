#!/usr/bin/env python3
"""art.py - draws Anginotron's artwork into assets/ and browser_images/ (needs Pillow).

Look: black and white, polka dots, checks and stripes, with yellow triangles. All drawn here from scratch;
no band logo, mask, photo or cover art is used.
"""
import math, os, random, sys
from PIL import Image, ImageDraw, ImageFilter
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import skin_art as A  # noqa: E402

OUT, TILES = os.path.join(HERE, "assets"), os.path.join(HERE, "browser_images")
BLACK, WHITE, YEL, GREY = "ff0b0b0b", "fff6f4ec", "ffffd60a", "ff2a2a2a"


def save(img, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)


def strip(frames, name):
    w, h = frames[0].w, frames[0].h
    s = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames):
        s.paste(f.image(), (0, i * h))
    save(s, os.path.join(OUT, name))


def tri(c, cx, cy, r, fill=YEL, outline=None, width=3, rot=0.0):
    pts = [(cx + r * math.sin(math.radians(rot + a)), cy - r * math.cos(math.radians(rot + a))) for a in (0, 120, 240)]
    c.polygon(pts, fill=fill, outline=outline, width=width)


def draw(c):
    return ImageDraw.Draw(c.img)


def dots(c, step=26, r0=3.0, r1=10.0, seed=1):
    """Polka dots on black, their size rolling like a wave, with the odd yellow triangle."""
    rnd = random.Random(seed)
    d = draw(c)
    row = 0
    y = 0.0
    while y < c.h + step:
        x = (row % 2) * step / 2
        while x < c.w + step:
            r = r0 + (r1 - r0) * (0.5 + 0.5 * math.sin(x * 0.011 + seed) * math.cos(y * 0.016 - seed))
            if rnd.random() < 0.05:
                rr, a = 12, rnd.choice((0, 180))
                d.polygon([(2 * (x + rr * math.sin(math.radians(a + k))), 2 * (y - rr * math.cos(math.radians(a + k)))) for k in (0, 120, 240)],
                          fill=A.rgba(YEL))
            else:
                d.ellipse([2 * (x - r), 2 * (y - r), 2 * (x + r), 2 * (y + r)], fill=A.rgba(WHITE))
            x += step
        y += step * 0.866
        row += 1


def label(c, col, text):
    x = A.SLOT_X[col] - 10
    f = A.font(23 * 2, "Bold")
    w = draw(c).textlength(text, font=f) / 2 + 2 * (len(text) - 1) * 0.75 + 46
    c.rect((x, 2, w, 33), YEL)
    tri(c, x + 17, 20, 10, BLACK)
    c.text(text, x + 34, 18, 23, BLACK, "Bold", "lm", spacing=1.5)


def panel(c, rect, white=False):
    c.panel(rect, radius=4, fill=WHITE if white else BLACK, outline=WHITE, width=3)


def page(name, heads, panels, seed, extra=None):
    c = A.Canvas(A.PAGE_W, A.PAGE_H, BLACK)
    dots(c, seed=seed)
    for r in panels:
        panel(c, r)
    for col, text in heads:
        label(c, col, text)
    if extra:
        extra(c)
    save(c.image(), os.path.join(OUT, name))


# ---- the three players ------------------------------------------------------------------------------------------------
# The scene is 598 x 408 and is cut into three columns, one film strip per player. src/Show.h picks the frames.
SCENE = (598, 408)
COLS = {"gtr": (0, 216), "tri": (216, 382), "drm": (382, 598)}
SS = A.SS


def pt(p):
    return (p[0] * SS, p[1] * SS)


def poly(d, pts, fill=None, line=None, w=3):
    if fill:
        d.polygon([pt(p) for p in pts], fill=A.rgba(fill))
    if line:
        d.line([pt(p) for p in list(pts) + [pts[0], pts[1]]], fill=A.rgba(line), width=int(w * SS), joint="curve")


def seg(d, a, b, w, col=WHITE, edge=BLACK):
    if edge:
        d.line([pt(a), pt(b)], fill=A.rgba(edge), width=int((w + 5) * SS))
    d.line([pt(a), pt(b)], fill=A.rgba(col), width=int(w * SS))


def disc(d, x, y, r, fill, line=None, w=3, ry=None):
    ry = ry or r
    d.ellipse([SS * (x - r), SS * (y - ry), SS * (x + r), SS * (y + ry)], fill=A.rgba(fill) if fill else None,
              outline=A.rgba(line) if line else None, width=int(w * SS))


def tri_pts(cx, cy, r, rot=0.0):
    return [(cx + r * math.sin(math.radians(rot + a)), cy - r * math.cos(math.radians(rot + a))) for a in (0, 120, 240)]


def bolt(d, x, y, s, rot=0.0):
    """A yellow spark: a thin triangle flying off."""
    r = math.radians(rot)
    tip = (x + s * math.sin(r), y - s * math.cos(r))
    n = (math.cos(r) * s * 0.28, math.sin(r) * s * 0.28)
    poly(d, [tip, (x + n[0], y + n[1]), (x - n[0], y - n[1])], YEL, BLACK, 2)


def eye(d, x, y, r, mode, look=(0.0, 0.0)):
    if mode == "closed":
        d.arc([SS * (x - r), SS * (y - r), SS * (x + r), SS * (y + r)], 20, 160, fill=A.rgba(BLACK), width=6 * SS)
        d.arc([SS * (x - r - 2), SS * (y - r - 4), SS * (x + r + 2), SS * (y + r - 4)], 20, 160, fill=A.rgba(WHITE), width=3 * SS)
        return
    if mode == "wide":
        r *= 1.32
    disc(d, x, y, r, WHITE, BLACK, 5)
    if mode == "dizzy":
        pts = [(x + (k / 40.0) * r * 0.78 * math.cos(k * 0.42), y + (k / 40.0) * r * 0.78 * math.sin(k * 0.42)) for k in range(41)]
        d.line([pt(p) for p in pts], fill=A.rgba(BLACK), width=4 * SS, joint="curve")
    elif mode == "cross":
        k = r * 0.5
        seg(d, (x - k, y - k), (x + k, y + k), 6, BLACK, None)
        seg(d, (x - k, y + k), (x + k, y - k), 6, BLACK, None)
    else:
        pr = r * (0.26 if mode == "wide" else 0.42)
        disc(d, x + look[0] * r * 0.5, y + look[1] * r * 0.5, pr, BLACK)


def body(img, cx, base, h, w, kind, lean=0.0, eye_mode="round", look=(0, 0), hat=(0, 0, 0), mouth=None, eye_r=27, eye_y=0.5):
    """One cone-shaped player: a patterned triangle with an eye and a small yellow triangle hat."""
    top, L, R = (cx + lean, base - h), (cx - w / 2, base), (cx + w / 2, base)
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).polygon([pt(p) for p in (top, L, R)], fill=255)
    fig = Image.new("RGBA", img.size, A.rgba(WHITE))
    d = ImageDraw.Draw(fig)
    x0, y0 = cx - w / 2, base - h
    if kind == "dots":
        for r in range(13):
            for k in range(10):
                disc(d, x0 + k * 28 + (r % 2) * 14, y0 + 10 + r * 25, 7.5, BLACK)
    elif kind == "stripes":
        n = 13
        for r in range(0, n, 2):
            d.rectangle([SS * x0, SS * (y0 + r * h / n), SS * (x0 + w), SS * (y0 + (r + 1) * h / n)], fill=A.rgba(BLACK))
    else:
        c = w / 6.0
        for r in range(int(h / c) + 1):
            for k in range(7):
                if (r + k) % 2:
                    d.rectangle([SS * (x0 + k * c), SS * (y0 + r * c), SS * (x0 + k * c + c), SS * (y0 + r * c + c)], fill=A.rgba(BLACK))
    img.paste(fig, (0, 0), mask)
    d = ImageDraw.Draw(img)
    poly(d, [top, L, R], None, WHITE, 4)
    ex, ey = cx + lean * (1 - eye_y) , base - h * eye_y
    if mouth:
        mx, my, mr, my2 = cx + lean * 0.3, base - h * 0.23, mouth[0], mouth[1]
        disc(d, mx, my, mr, BLACK, WHITE, 4, my2)
        if len(mouth) > 2:                                          # the tongue
            d.rounded_rectangle([SS * (mx - mr * 0.5), SS * my, SS * (mx + mr * 0.5), SS * (my + mouth[2])], int(mr * 0.5 * SS),
                                fill=A.rgba(YEL), outline=A.rgba(BLACK), width=3 * SS)
    eye(d, ex, ey, eye_r, eye_mode, look)
    poly(d, tri_pts(top[0] + hat[0], top[1] + 4 + hat[1], 17, hat[2]), YEL, BLACK, 3)


_BACK = None


def backdrop():
    global _BACK
    if _BACK is None:
        c = A.Canvas(SCENE[0], SCENE[1], BLACK)
        tri(c, 299, 240, 240, YEL)
        d = draw(c)
        for k in range(28):
            for row in range(2):
                if (k + row) % 2:
                    d.rectangle([SS * k * 22, SS * (364 + row * 22), SS * (k * 22 + 22), SS * (386 + row * 22)], fill=A.rgba(WHITE))
        _BACK = c.img
    return _BACK.copy()


# frame -> pose. Guitarist: 0 rest, 1-3 lead (two attacks, a shake), 4-6 bass (two stomps, a shake)
GTR = [dict(),
       dict(lean=-34, h=274, tilt=-24, hot=0, eye="wide", look=(0.3, -0.7), sparks=((206, 120, 30), (170, 96, -5))),
       dict(lean=30, h=280, dx=7, tilt=-10, hot=0, eye="closed", sparks=((206, 176, 60), (196, 140, 25))),
       dict(lean=-12, h=272, dx=-4, tilt=-17, hot=0, look=(0.8, -0.4)),
       dict(lean=16, h=216, w=172, tilt=16, hot=1, eye="closed", stomp=1),
       dict(lean=-20, h=230, w=164, dx=-5, tilt=8, hot=1, eye="wide", look=(0.2, 0.8), stomp=2),
       dict(lean=6, h=246, w=158, dx=4, tilt=5, hot=1, look=(0.6, 0.6))]


def gtr(f):
    p = GTR[f]
    img = backdrop()
    cx, base = 88 + p.get("dx", 0), 366
    h = p.get("h", 262)
    body(img, cx, base, h, p.get("w", 152), "dots", p.get("lean", 5), p.get("eye", "round"), p.get("look", (0.5, 0.2)))
    d = ImageDraw.Draw(img)
    a = math.radians(-13 + p.get("tilt", 0))
    ux, uy = math.cos(a), math.sin(a)
    nx, ny = -uy, ux
    ox, oy = cx - 34, base - h * 0.27
    for k in (0, 1):                                                # upper neck: guitar, lower neck: bass
        hot = p.get("hot") == k
        bx, by = ox + nx * 27 * k, oy + ny * 27 * k
        P = lambda u, v: (bx + ux * u + nx * v, by + uy * u + ny * v)
        poly(d, [P(-12, -11), P(44, -8), P(44, 9), P(-12, 12)], YEL if hot else BLACK, WHITE, 3)
        seg(d, P(44, 0), P(136, 0), 8 if k == 0 else 10, YEL if hot else WHITE)
        for q in range(11):                                         # twice the frets
            seg(d, P(50 + q * 8, -4), P(50 + q * 8, 4), 1.5, BLACK, None)
        poly(d, tri_pts(*P(142, 0), 10, math.degrees(a) + 90), YEL, BLACK, 2)
    for s in p.get("sparks", ()):
        bolt(d, s[0] - 6, s[1], 30, s[2])
    if p.get("stomp"):
        for x, r in ((14, -62), (34, -40), (150, 42), (172, 62)):
            bolt(d, x + (4 if p["stomp"] == 2 else 0), 360, 22, r)
    return img


# Triangle player: 0 rest, 1-11 the triangle gag, 12-13 the wail
def tri_player(f):
    img = backdrop()
    cx, base = 299, 352
    H, W = 168, 112
    rot, lift, hat, em, look, mouth, sw = 0, 0, (0, 0, 0), "round", (-0.4, 0.2), None, 0
    held = True
    if f == 1: sw, em, look = 26, "wide", (0, 0.6)
    elif f == 2: sw, lift, em, hat = -24, 26, "wide", (0, -22, 20)
    elif f == 3: lift, rot, hat, held = 92, 45, (0, 0, 0), False
    elif f == 4: lift, rot, held, em = 128, 135, False, "dizzy"
    elif f == 5: lift, rot, held, em = 134, 225, False, "dizzy"
    elif f == 6: lift, rot, held, em = 88, 315, False, "dizzy"
    elif f == 7: H, W, em, hat = 104, 150, "closed", (0, -86, 0)
    elif f == 8: H, W, em, hat = 188, 100, "dizzy", (0, -48, 120)
    elif f == 9: em, mouth, hat = "cross", (17, 11, 34), (-7, 2, -24)
    elif f == 10: em, mouth, hat = "dizzy", (17, 11, 22), (7, 2, 24)
    elif f == 11: em, look = "round", (0.5, -0.6)
    elif f == 12: em, mouth, H = "closed", (22, 25), 184
    elif f == 13: em, mouth, H, W = "wide", (27, 18), 172, 122
    if rot:
        lay = Image.new("RGBA", img.size, (0, 0, 0, 0))
        body(lay, cx, base, 146, 104, "checks", 0, em, look, hat, None, 25, 0.44)
        lay = lay.rotate(-rot, Image.BICUBIC, center=pt((cx, base - 58)), translate=(0, -lift * SS))
        img.alpha_composite(lay)
    else:
        body(img, cx, base - lift, H, W, "checks", 0, em, look, hat, mouth, 26 if H > 120 else 22, 0.52)
    d = ImageDraw.Draw(img)
    if held and f not in (7, 9, 10, 12, 13):                        # the triangle, swinging
        ty = base - lift - 30
        for col, w in ((BLACK, 11), (YEL, 6)):
            poly(d, tri_pts(cx - 2, ty, 25, sw), None, col, w)
        seg(d, (cx + 52, ty + 16), (cx + (14 if f == 1 else 34), ty - (0 if f == 1 else 12)), 4)
    if f == 1:
        for x, y, r in ((236, 316, -70), (246, 282, -40), (356, 282, 45)):
            bolt(d, x, y, 24, r)
    if rot:                                                         # it flies along on its own
        poly(d, tri_pts(cx + 48 - f * 4, 330 - (f % 2) * 12, 20, f * 50), None, BLACK, 9)
        poly(d, tri_pts(cx + 48 - f * 4, 330 - (f % 2) * 12, 20, f * 50), None, YEL, 5)
    if f in (12, 13):
        k = 0 if f == 12 else 8
        for x, y, r in ((238 - k / 2, 300, -80), (240, 268 - k, -55), (360 + k / 2, 300, 80), (358, 268 - k, 55)):
            bolt(d, x, y, 22 + k, r)
    if f == 7:
        for x, r in ((226, -60), (372, 60)):
            bolt(d, x, 350, 22, r)
    return img


# Drummer: 0 rest, 1 left hand on the snare, 2 right hand on the tom, 3 kick, 4 hi-hat, 5 crash, 6 kick and snare, 7 sticks up
def drm(f):
    img = backdrop()
    kick, crash = f in (3, 6), f == 5
    cx = 492
    h = {0: 262, 1: 256, 2: 256, 3: 240, 4: 260, 5: 290, 6: 236, 7: 270}[f]
    lean = {1: -14, 2: 14, 4: 20, 5: -4, 7: -6}.get(f, 0)
    em = "closed" if f == 6 else "wide" if (crash or f == 3) else "round"
    look = {1: (-0.7, 0.6), 2: (0.6, 0.6), 4: (0.9, 0.0), 7: (0, -0.5)}.get(f, (0, 0.3))
    body(img, cx, 366 - (8 if crash else 0), h, 168 + (10 if kick else 0), "stripes", lean, em, look)
    d = ImageDraw.Draw(img)
    # cymbals: hi-hat on the right, crash on the left
    hy, cy = 246 + (6 if f == 4 else 0), 226
    seg(d, (580, 366), (580, hy), 3)
    disc(d, 576, hy + 7, 19, YEL, BLACK, 2, 4)
    disc(d, 576, hy, 19, YEL, BLACK, 2, 4)
    seg(d, (404, 366), (404, cy), 3)
    if crash:
        poly(d, [(386, cy + 12), (392, cy + 4), (424, cy - 14), (420, cy - 4)], YEL, BLACK, 2)
    else:
        disc(d, 405, cy, 20, YEL, BLACK, 2, 4)
    # bass drum in front
    r = 41 if kick else 35
    disc(d, cx, 340, r, WHITE, BLACK, 5)
    poly(d, tri_pts(cx, 344, r * 0.62), YEL, BLACK, 3)
    for (x, y, rx, on) in ((436, 306, 30, f in (1, 6)), (548, 306, 30, f == 2)):
        y += 4 if on else 0
        d.rectangle([SS * (x - rx), SS * y, SS * (x + rx), SS * (y + 34)], fill=A.rgba(BLACK))
        d.line([pt(q) for q in ((x - rx, y), (x - rx, y + 34), (x + rx, y + 34), (x + rx, y))], fill=A.rgba(WHITE), width=3 * SS)
        for k in range(4):
            poly(d, tri_pts(x - rx + 10 + k * (rx * 2 - 20) / 3, y + 21, 7), YEL if (k % 2) != on else WHITE)
        disc(d, x, y, rx, YEL if on else WHITE, BLACK, 3, 8)
    # hands and sticks
    left = {1: ((458, 276), (430, 304)), 5: ((446, 262), (412, 220)), 6: ((458, 276), (430, 304)), 7: ((456, 262), (440, 206))}
    right = {2: ((530, 276), (554, 304)), 4: ((548, 268), (578, 240)), 5: ((536, 256), (560, 188)), 7: ((530, 262), (546, 206))}
    for tab, rest in ((left, ((456, 284), (424, 270))), (right, ((530, 284), (562, 270)))):
        a, b = tab.get(f, rest)
        seg(d, a, b, 5)
        disc(d, a[0], a[1], 7, WHITE, BLACK, 3)
    marks = {1: ((408, 292, -50), (466, 290, 25)), 2: ((522, 290, -25), (580, 292, 50)), 4: ((590, 226, 40), (560, 226, -30)),
             5: ((392, 200, -30), (424, 194, 15), (400, 250, -110)), 3: ((446, 366, -70), (538, 366, 70)),
             6: ((446, 366, -70), (538, 366, 70), (408, 292, -50))}.get(f, ())
    for x, y, q in marks:
        bolt(d, x, y, 22, q)
    return img


STRIPS = {"gtr": (gtr, len(GTR)), "tri": (tri_player, 14), "drm": (drm, 8)}


def trio():
    for name, (fn, n) in STRIPS.items():
        x0, x1 = COLS[name]
        out = Image.new("RGB", (x1 - x0, SCENE[1] * n))
        for f in range(n):
            im = fn(f)
            d = ImageDraw.Draw(im)
            d.rectangle([0, 0, im.width - 1, im.height - 1], outline=A.rgba(WHITE), width=3 * SS)
            im = im.resize(SCENE, Image.LANCZOS).crop((x0, 0, x1, SCENE[1]))
            out.paste(im.convert("RGB"), (0, f * SCENE[1]))
        save(out, os.path.join(OUT, "player_%s.png" % name))


METERS = [("4/4", (3, 3, 2)), ("5/8", (3, 2)), ("5/4", (3, 3, 2, 2)), ("7/8", (2, 2, 3)), ("7/8", (3, 2, 2)), ("7/4", (4, 4, 3, 3)),
          ("9/8", (2, 2, 2, 3)), ("10/4", (3, 3, 4, 3, 3, 4)), ("11/8", (3, 3, 3, 2)), ("12/8", (3, 3, 3, 3)),
          ("13/8", (3, 3, 3, 2, 2)), ("15/8", (4, 4, 4, 3)), ("17/4", (4, 4, 4, 4, 4, 4, 4, 3, 3))]


METER_H = 292


def meters():
    """One frame per Meter choice (same order as kMeters in src/Riff.h): each row is a group, yellow = accent."""
    frames = []
    for name, groups in METERS:
        c = A.Canvas(278, METER_H, BLACK)
        c.text(name, 139, 34, 58, WHITE, "Black", "mm")
        c.rect((24, 68, 230, 4), YEL)
        room = METER_H - 82
        step = min(62, room / len(groups))
        y = 78 + step / 2 + (room - step * len(groups)) / 2
        rr = min(27, step * 0.50)
        for g in groups:
            for k in range(g):
                x = 139 + (k - (g - 1) / 2) * 58
                if k == 0:
                    tri(c, x, y + rr * 0.2, rr, YEL)
                else:
                    c.dot(x, y, rr * 0.55, WHITE)
            y += step
        frames.append(c)
    strip(frames, "meter_strip.png")


def generate():
    """The main switch of the GENERATE page, dark and lit, and the covers that lie over the page while it is off."""
    W, H = GEN_BUTTON[2:]
    for on in (0, 1):
        c = A.Canvas(W, H, "00000000")
        if on:
            glow = Image.new("L", c.img.size, 0)
            ImageDraw.Draw(glow).rounded_rectangle([14 * SS, 14 * SS, (W - 14) * SS, (H - 14) * SS], 10 * SS, fill=255)
            glow = glow.filter(ImageFilter.GaussianBlur(8 * SS))
            halo = Image.new("RGBA", c.img.size, A.rgba(YEL)); halo.putalpha(glow)
            c.composite(halo)
        c.panel((20, 20, W - 40, H - 40), radius=8, fill="ffffe04a" if on else "ff161616", outline="fffff6c0" if on else "ff6a6a6a", width=3)
        col = BLACK if on else "ff8a8a8a"
        tri(c, 56, H / 2 + 5, 20, col if on else "00000000", None if on else col, 3)
        c.text("GENERATE", 92, H / 2 - 13, 29, col, "Bold", "lm"); c.text("ON" if on else "OFF", 92, H / 2 + 19, 25, col, "Bold", "lm")
        save(c.image(), os.path.join(OUT, "generate_%s.png" % ("on" if on else "off")))
    for k, (x, y, w, h) in enumerate(GEN_COVERS):
        c = A.Canvas(w, h, "b80b0b0b")
        save(c.image(), os.path.join(OUT, "cover_%d.png" % k))


COUNT_X, COUNT_Y = 985, 498                      # what the MPC counts in, on the GENERATE page
GEN_BUTTON = (18, 40, 288, 142)
GEN_COVERS = [(18, 188, 288, 420), (338, 40, 288, 568), (658, 40, 288, 568)]


def pages():
    cr = A.column_rect
    sp = A.span_rect

    def play(c):
        x, y, w, h = sp(2, 3, 3, 3)
        panel(c, (x, y, w, h))
        for i, (a, b) in enumerate((("DRUMS", "C1 - D#2"), ("BASS", "E2 - D#4"), ("LEAD", "E4 and up"))):
            cx = x + w * (i + 0.5) / 3
            tri(c, cx - 74, y + 38, 12, YEL)
            c.text(a, cx - 54, y + 36, 27, WHITE, "Bold", "lm", spacing=1)
            c.text(b, cx, y + 78, 24, "ffcfcfcf", "Regular", "mm")
    page("page_play.png", [(0, "PADS"), (1, "MIX"), (2, "ANGINOTRON")], [cr(0), cr(1), sp(2, 3, 0, 2)], 1, play)
    def counting(c):
        x, y, w, h = cr(3)
        c.rect((x + 14, COUNT_Y - 34, w - 28, 2), "ff4a4a4a")
        c.text("MPC COUNT-IN", x + w / 2, COUNT_Y - 14, 23, WHITE, "Bold", "mm", spacing=1)
    page("page_seq.png", [(0, "GROOVE"), (1, "RIFF"), (2, "LOOPS"), (3, "METER")], [cr(0), cr(1), cr(2), cr(3)], 2, counting)
    page("page_steps.png", [(0, "ONE STEP PER EIGHTH NOTE"), (2, "SET RIFF TO OWN (0) ON GENERATE")], [cr(0), cr(1), cr(2), cr(3)], 3)
    page("page_guitar.png", [(0, "AMP"), (1, "STRINGS"), (2, "PEDALS"), (3, "PHRASING")], [cr(0), cr(1), cr(2), cr(3)], 4)

    def rhythm(c):
        x, y, w, h = cr(3, 2, 3)
        c.rect((x, y, w, h), WHITE)
        d = draw(c)
        for r in range(int(h // 32) + 1):
            for k in range(int(w // 32) + 1):
                if (r + k) % 2:
                    d.rectangle([2 * (x + k * 32), 2 * (y + r * 32), 2 * min(x + w, x + k * 32 + 32) - 1, 2 * min(y + h, y + r * 32 + 32) - 1], fill=A.rgba(BLACK))
        tri(c, x + w / 2, y + h / 2 + 34, 148, YEL, BLACK, 8)
        ex, ey = x + w / 2, y + h / 2 + 40
        c.ellipse((ex - 46, ey - 46, 92, 92), fill=WHITE, outline=BLACK, width=8)
        c.dot(ex + 12, ey + 8, 19, BLACK)
    page("page_rhythm.png", [(0, "BASS"), (1, "DRUMS"), (2, "KIT AND ROOM"), (3, "LEVEL AND HIT")], [cr(0), cr(1), cr(2), cr(3, 0, 1), cr(3, 2, 3)], 5, rhythm)

    def triangle(c):
        for x, y, w, h in (cr(3, 2, 3), cr(1, 3, 3)):
            c.rect((x, y, w, h), YEL)
        x, y, w, h = cr(3, 2, 3)
        c.img.paste(tri_player(9).crop((int(216 * SS), int(150 * SS), int(382 * SS), int(360 * SS))).resize((int((h - 6) * SS * 166 / 210), int((h - 6) * SS)), Image.LANCZOS),
                    (int((x + (w - (h - 6) * 166 / 210) / 2) * SS), int((y + 3) * SS)))
        draw(c).rectangle([x * SS, y * SS, (x + w) * SS, (y + h) * SS], outline=A.rgba(WHITE), width=3 * SS)
        x, y, w, h = cr(1, 3, 3)
        for k in range(5):
            tri(c, x + w * (k + 0.5) / 5, y + h / 2 + 8, 27, None if k % 2 else BLACK, BLACK, 5, 180 * (k % 2))
    page("page_triangle.png", [(0, "TRIANGLE"), (1, "HOW HE PLAYS"), (2, "WAIL"), (3, "SHOW")],
         [cr(0), cr(1, 0, 2), cr(1, 3, 3), cr(2), cr(3, 0, 1), cr(3, 2, 3)], 6, triangle)


# ---- the two step sequencers ------------------------------------------------------------------------------------------
# Geometry shared with skins.py, which places the buttons.
GX, GY, CW, CH, ROWS, COLS16 = 150, 96, 70, 56, 8, 16
HEAD_Y, PLAY_Y = 60, 84
DRUM_NAMES = [["KICK", "SNARE", "HAT", "OPEN HAT", "GHOST", "RIM", "TAMB", "COWBELL"],
              ["LOW TOM", "MID TOM", "HIGH TOM", "RIDE", "CRASH", "STACK", "TRIANGLE", "WAIL"]]


def button(stem, text, w, h, size=22, lamp=False):
    """An on and an off picture. The off picture of a page button is empty, see pages_strip()."""
    for on in (0, 1):
        c = A.Canvas(w, h, "00000000")
        c.panel((1, 1, w - 2, h - 2), radius=4, fill=YEL if on else BLACK, outline=YEL if on else WHITE, width=2)
        col = BLACK if on else WHITE
        if lamp:
            c.dot(20, h / 2, 7, "ffd01010" if on else "ff6a6a6a")
        c.text(text, w / 2 + (10 if lamp else 0), h / 2, size, col, "Bold", "mm")
        save(c.image(), os.path.join(OUT, "%s_%s.png" % (stem, "on" if on else "off")))


def sequencers():
    H = CH * ROWS
    # one column of the grid: past the end of the pattern, plain, start of a group, start of a bar
    frames = []
    for k in range(4):
        c = A.Canvas(CW, H, BLACK)
        if k:
            c.rect((0, 0, CW, H), (None, "ff262626", "ff4a4a4a", "ff6b5c08")[k])
            for r in range(ROWS):
                c.panel((4, r * CH + 4, CW - 8, CH - 8), radius=4, fill=(None, "ff101010", "ff1c1c1c", "ff241f04")[k], outline="ff5a5a5a", width=1)
        else:
            for r in range(ROWS):
                c.dot(CW / 2, r * CH + CH / 2, 3, "ff333333")
        frames.append(c)
    strip(frames, "seq_col.png")
    # one cell: off, tail of a long note, (unused), soft, normal, accent
    frames = []
    for k in range(6):
        c = A.Canvas(CW, CH, "00000000")
        if k == 1:
            c.rect((0, CH / 2 - 7, CW, 14), "fff6f4ec")
        elif k == 3:
            tri(c, CW / 2, CH / 2 + 4, 17, BLACK, WHITE, 4)
        elif k == 4:
            c.panel((6, 6, CW - 12, CH - 12), radius=4, fill=WHITE)
            tri(c, CW / 2, CH / 2 + 4, 15, BLACK)
        elif k == 5:
            c.panel((6, 6, CW - 12, CH - 12), radius=4, fill=YEL)
            tri(c, CW / 2, CH / 2 + 5, 19, BLACK)
        frames.append(c)
    strip(frames, "seq_cell.png")
    # the playhead: a thin line of 16 lamps
    frames = []
    for k in range(17):
        c = A.Canvas(CW * 16, 10, BLACK)
        if k:
            c.rect((CW * (k - 1) + 3, 1, CW - 6, 8), YEL)
        frames.append(c)
    strip(frames, "seq_play.png")
    # which pages exist
    frames = []
    for n in range(1, 11):
        c = A.Canvas(480, 48, BLACK)
        for k in range(n):
            c.panel((k * 48 + 2, 1, 44, 46), radius=4, fill=BLACK, outline=WHITE, width=2)
            c.text(str(k + 1), k * 48 + 24, 24, 22, WHITE, "Bold", "mm")
        frames.append(c)
    strip(frames, "seq_pages.png")
    for k in range(10):
        c = A.Canvas(48, 48, "00000000")
        c.panel((2, 1, 44, 46), radius=4, fill=YEL)
        c.text(str(k + 1), 24, 24, 22, BLACK, "Bold", "mm")
        save(c.image(), os.path.join(OUT, "seq_page%d_on.png" % (k + 1)))
    Image.new("RGBA", (48, 48)).save(os.path.join(OUT, "seq_clear.png"))
    # the names of the drum rows, both banks
    frames = []
    for bank in DRUM_NAMES:
        c = A.Canvas(GX - 12, H, BLACK)
        for r, n in enumerate(bank):
            c.text(n, GX - 22, r * CH + CH / 2, 23, WHITE, "Bold", "rm")
        frames.append(c)
    strip(frames, "seq_names.png")
    for n in ("1", "2", "4", "8"):
        button("len_" + n, n, 48, 48)
    for n in ("16", "32", "64"):
        button("len_" + n, n, 50, 48)
    button("seq_onoff", "PLAY STEPS", 140, 48)
    button("seq_rec", "REC", 84, 48, lamp=True)
    for stem, text, w in (("draw_soft", "SOFT", 80), ("draw_normal", "NORMAL", 100), ("draw_accent", "ACCENT", 100),
                          ("bank_0", "KIT", 74), ("bank_1", "TOMS +", 94), ("cmd_up", "HIGHER", 92), ("cmd_down", "LOWER", 88)):
        button(stem, text, w, 48)
    for stem, text, w in (("cmd_copy", "COPY BAR", 102), ("cmd_paste", "PASTE BAR", 110), ("cmd_riff", "FROM RIFF", 108), ("cmd_clear", "CLEAR", 70), ("cmd_undo", "UNDO", 64)):
        button(stem, text, w, 48, size=20)
    for stem, text, w in (("count_0", "OFF", 80), ("count_1", "1 BAR", 92), ("count_2", "2 BARS", 98), ("count_rec", "RECORD", 118), ("count_play", "REC + PLAY", 154)):
        button(stem, text, w, 48)
    # PASTE BAR is grey until a bar has been copied
    frames = []
    for full in (0, 1):
        c = A.Canvas(110, 48, "ff161616")
        c.panel((1, 1, 108, 46), radius=4, fill=BLACK, outline=YEL if full else "ff5a5a5a", width=2)
        c.text("PASTE BAR", 55, 24, 20, YEL if full else "ff7a7a7a", "Bold", "mm")
        frames.append(c)
    strip(frames, "paste_ready.png")
    for n in (1, 2, 3, 4, 6, 8):
        button("note_%d" % n, str(n), 48, 48)
    # the two backgrounds
    for name, bass in (("page_drumseq.png", False), ("page_bassseq.png", True)):
        c = A.Canvas(A.PAGE_W, A.PAGE_H, BLACK)
        c.rect((0, 0, A.PAGE_W, 56), "ff161616"); c.rect((0, 556, A.PAGE_W, A.PAGE_H - 556), "ff161616")
        for k in range(16):
            c.text(str(k + 1), GX + CW * (k + 0.5), HEAD_Y + 11, 22, WHITE, "Bold", "mm")
        c.text("BASS" if bass else "DRUMS", GX - 22, HEAD_Y + 13, 25, YEL, "Bold", "rm")
        c.text("BARS", 304, 28, 22, WHITE, "Bold", "rm")
        c.text("STEPS", 580, 28, 22, WHITE, "Bold", "rm")
        c.text("PAGE", 790, 28, 22, WHITE, "Bold", "rm")
        if bass:
            c.text("LENGTH", 288, 588, 22, WHITE, "Bold", "rm")
        save(c.image(), os.path.join(OUT, name))


def tile():
    c = A.Canvas(270, 110, BLACK)
    dots(c, step=22, r0=2.5, r1=7.5, seed=6)
    tri(c, 135, 76, 92, YEL, BLACK, 5)
    lay = c.layer()
    f = A.font(43 * 2, "Black")
    for off, alpha in ((14, 255),):
        ImageDraw.Draw(lay).text((270, 112), "ANGINOTRON", font=A.font(41 * 2, "Black"), fill=(0, 0, 0, alpha), anchor="mm", stroke_width=off, stroke_fill=(0, 0, 0, alpha))
    c.composite(lay)
    c.text("ANGINOTRON", 135, 56, 41, WHITE, "Black", "mm")
    img = c.image()
    m = Image.new("L", (1080, 440), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, 1079, 439], 16, fill=255)
    img.putalpha(m.resize((270, 110), Image.LANCZOS))
    save(img, os.path.join(TILES, "soundsmode.png"))
    p = A.Canvas(110, 110, YEL)
    d = draw(p)
    for r in range(8):
        for k in range(8):
            x, y = k * 18 + (r % 2) * 9, r * 16
            d.ellipse([2 * (x - 5), 2 * (y - 5), 2 * (x + 5), 2 * (y + 5)], fill=A.rgba(BLACK))
    tri(p, 58, 55, 40, BLACK, None, 1, 90)
    A.track_edit_icon(p.image(), os.path.join(TILES, "trackedit.png"))


if __name__ == "__main__":
    pages(); generate(); trio(); meters(); sequencers(); tile()
