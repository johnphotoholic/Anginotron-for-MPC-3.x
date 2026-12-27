#!/usr/bin/env python3
"""skins.py - draws Anginotron OUT's page and writes skins/. Order: build --target native, skins.py, full build."""
import os, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, "..", "Anginotron"), os.path.join(HERE, "..", "..", "tools")]
import art  # noqa: E402  (Anginotron's drawing helpers)
import gen_ui as G  # noqa: E402
import skin_art as A  # noqa: E402
from art import BLACK, WHITE, YEL  # noqa: E402

ASSETS, SKINS, PARAMS = os.path.join(HERE, "assets"), os.path.join(HERE, "skins"), os.path.join(HERE, "build", "params.json")
PARTS = ("LEAD", "GUITARS", "BASS", "DRUMS", "TRIANGLE")
PX, PY, PW, PH = 28, 74, 236, 150            # the five instrument buttons
MX, MY, MW, MH = 28, 312, 590, 118           # Move and Copy, one above the other


def draw_all():
    art.OUT = ASSETS
    c = A.Canvas(A.PAGE_W, A.PAGE_H, BLACK)
    art.dots(c, seed=4)
    for r in ((14, 34, 1252, 208), (14, 276, 618, 336), (648, 276, 618, 128), (648, 420, 618, 192)):
        art.panel(c, r)
    for x, y, w, text in ((14, 4, 420, "PLAY ON THIS TRACK"), (14, 246, 420, "IN THE MAIN MIX"), (648, 246, 300, "CONNECTION")):
        c.rect((x, y, w, 32), YEL); art.tri(c, x + 18, y + 18, 10, BLACK); c.text(text, x + 38, y + 16, 23, BLACK, "Bold", "lm", spacing=1.5)
    for i, text in enumerate(("Insert this effect on any track, best an empty audio track.",
                              "Add the MPC's own effects after it.")):
        c.text(text, 672, 462 + 32 * i, 22, WHITE, "SemiBold", "lm")
    art.save(c.image(), os.path.join(ASSETS, "page_out.png"))
    for on in (0, 1):
        for i, name in enumerate(PARTS):
            b = A.Canvas(PW, PH, "00000000")
            b.panel((2, 2, PW - 4, PH - 4), radius=4, fill=YEL if on else BLACK, outline=WHITE, width=3)
            col = BLACK if on else WHITE
            for k in range(i + 1):
                art.tri(b, PW / 2 + 32 * (k - i / 2), 52, 16, col)
            b.text(name, PW / 2, 108, 34, col, "Bold", "mm")
            art.save(b.image(), os.path.join(ASSETS, "part_%d_%s.png" % (i, "on" if on else "off")))
        for i, (name, what) in enumerate((("MOVE", "Only on this track, no longer in Anginotron's mix"), ("COPY", "On this track and also in Anginotron's mix"))):
            b = A.Canvas(MW, MH, "00000000")
            b.panel((2, 2, MW - 4, MH - 4), radius=4, fill=YEL if on else BLACK, outline=WHITE, width=3)
            col = BLACK if on else WHITE
            b.text(name, 24, 40, 34, col, "Bold", "lm"); b.text(what, 24, 84, 22, col, "SemiBold", "lm")
            art.save(b.image(), os.path.join(ASSETS, "mode_%d_%s.png" % (i, "on" if on else "off")))
    frames = []
    for col, text, sub in (("ff5a5a5a", "NO ANGINOTRON", "Load Anginotron on another track of this project"), (WHITE, "CONNECTED", "Waiting for this instrument to play"),
                           (YEL, "PLAYING", "The instrument comes out of this track")):
        f = A.Canvas(596, 96, BLACK)
        art.tri(f, 48, 54, 34, col); f.text(text, 104, 32, 30, col if col != "ff5a5a5a" else WHITE, "Bold", "lm"); f.text(sub, 104, 68, 21, WHITE, "SemiBold", "lm")
        frames.append(f)
    art.strip(frames, "lamp.png")


def main():
    draw_all()
    P = {p.name: p for p in G.load_params(PARAMS)}

    def button(param, stem, x, y, w, h, i, group):
        return G.entry("%s %d" % (param, i), "Button", G.button_data("%s_%d_on.png" % (stem, i), "%s_%d_off.png" % (stem, i), i, group),
                       "%d %d %d %d" % (x, y, w, h), "No", "Show", "Always", remap=[("Data", P[param].handle)])

    lamp = G.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "lamp.png"), ("numFrames", 3), ("handleName", "Data"))
    mine = [button("Instrument", "part", PX + i * (PW + 11), PY - 10, PW, PH, i, 5) for i in range(5)]
    mine += [button("Mode", "mode", MX, MY - 14 + i * (MH + 14) + 14, MW, MH, i, 2) for i in range(2)]
    mine += [G.entry("lamp", "Image", lamp, "658 296 596 96", "No", "Show", "Always", remap=[("Data", P["Lamp"].handle)])]
    plain_tab, plain_tui, plain_q = G.tab_component, G.build_tui, G.build_qlinks
    G.tab_component = lambda page, style, extra=(): plain_tab(page, style, list(extra) + mine)

    def qpages(pages):
        links = ["Instrument", None, None, None, "Mode", None, None, None, "Level", None, None, None] + [None] * 4
        return [G.Page(p.name, [G.Control("knob", P[q]) if q else G.Control("empty") for q in links], p.background) for p in pages]

    def tui(pages, *a, **k):
        t = plain_tui(pages, *a, **k)
        data = next(v for key, v in t if key == "pageData")
        for i, (key, _) in enumerate(data):
            if key == "replacementStrings":
                data[i] = (key, [G.obj(("key", p.handle), ("value", list(p.choices))) for p in P.values() if p.is_discrete])
        return t

    G.build_tui, G.build_qlinks = tui, lambda pages, *a, **k: plain_q(qpages(pages), *a, **k)
    G.qlink_rects = lambda page, *a: []
    shutil.rmtree(SKINS, ignore_errors=True)
    os.makedirs(SKINS)
    G.generate(PARAMS, os.path.join(HERE, "ui.json"), SKINS, assets_dir=ASSETS, kit_cache=os.path.join(HERE, "build"))
    for f in sorted(os.listdir(ASSETS)):
        if f.endswith(".png"):
            shutil.copy(os.path.join(ASSETS, f), SKINS)


if __name__ == "__main__":
    main()
