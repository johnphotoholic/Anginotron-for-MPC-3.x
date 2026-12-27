#!/usr/bin/env python3
"""skins.py - writes skins/ (TUI.json, Q-Links.json, pictures) from ui.json and the built plugin's params.json.

The SDK's generator draws every page except the two step sequencers, which need a grid of buttons it does not have.
This runs it with its own two pages in place of theirs. Order: art.py, build --target native, skins.py, full build.
"""
import os, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "tools")]
import gen_ui as G  # noqa: E402
from art import GX, GY, CW, CH, ROWS, COLS16, PLAY_Y, GEN_BUTTON, GEN_COVERS, COUNT_X, COUNT_Y  # noqa: E402
from PIL import Image  # noqa: E402

ASSETS, SKINS, PARAMS = os.path.join(HERE, "assets"), os.path.join(HERE, "skins"), os.path.join(HERE, "build", "params.json")
P = {p.name: p for p in G.load_params(PARAMS)}
BARS = ("1", "2", "4", "8")


def strip(name, image, frames, param, x, y, w, h):
    data = G.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))
    return G.entry(name, "Image", data, "%d %d %d %d" % (x, y, w, h), "No", "Show", "Always", remap=[("Data", P[param].handle)])


def button(param, on, off, x, y, ident=1, group=1, size=None):
    w, h = size or Image.open(os.path.join(ASSETS, off)).size
    return G.entry("%s %d" % (param, ident), "Button", G.button_data(on, off, ident, group), "%d %d %d %d" % (x, y, w, h),
                   "No", "Show", "Always", remap=[("Data", P[param].handle)])


def value(param, x, y, w, h, size, justify, label="Value", colour="fff6f4ec"):
    return G.entry(param + " text", "Label", G.label_data(label, colour, size, justify, weight="SemiBold"), "%d %d %d %d" % (x, y, w, h),
                   "No", "Show", "Always", remap=[("Data", P[param].handle)])


def row(param, stems, x, y, gap=2):
    out = []
    for i, stem in enumerate(stems):
        out.append(button(param, stem + "_on.png", stem + "_off.png", x, y, i, len(stems)))
        x += Image.open(os.path.join(ASSETS, stem + "_off.png")).width + gap
    return out


def sequencer(bass):
    n, c = ("Bass", "B") if bass else ("Drum", "D")
    out = [button(n + " Seq", "seq_onoff_on.png", "seq_onoff_off.png", 8, 4), button(n + " Rec", "seq_rec_on.png", "seq_rec_off.png", 152, 4)]
    x = 308
    for i, stem in enumerate(["len_" + b for b in BARS] + ["len_16", "len_32", "len_64"]):
        if i == 4:
            x = 584
        out.append(button(n + " Length", stem + "_on.png", stem + "_off.png", x, 4, i, 7))
        x += Image.open(os.path.join(ASSETS, stem + "_off.png")).width + 2
    out.append(strip("pages", "seq_pages.png", 10, n + " Pages", 794, 4, 480, 48))
    out += [button(n + " Page", "seq_page%d_on.png" % (i + 1), "seq_clear.png", 794 + 48 * i, 4, i, 10) for i in range(10)]
    out.append(strip("playhead", "seq_play.png", 17, n + " Playhead", GX, PLAY_Y, CW * COLS16, 10))
    out += [strip("column %d" % (i + 1), "seq_col.png", 4, "%s Col %d" % (c, i + 1), GX + CW * i, GY, CW, CH * ROWS) for i in range(COLS16)]
    if bass:
        out += [value("B Row %d" % (r + 1), 8, GY + CH * r, GX - 30, CH, 27.0, "right verticallyCentred") for r in range(ROWS)]
    else:
        out.append(strip("names", "seq_names.png", 2, "Drum Rows", 0, GY, GX - 12, CH * ROWS))
    cells = [("%s Cell %d" % (c, r * COLS16 + k + 1), GX + CW * k, GY + CH * r) for r in range(ROWS) for k in range(COLS16)]
    out += [strip(p, "seq_cell.png", 6, p, x, y, CW, CH) for p, x, y in cells]
    out += [button(p, "seq_clear.png", "seq_clear.png", x, y, size=(CW, CH)) for p, x, y in cells]
    y = 564
    if bass:
        out += [button("Rows Up", "cmd_up_on.png", "cmd_up_off.png", 8, y), button("Rows Down", "cmd_down_on.png", "cmd_down_off.png", 102, y)]
        out += row("Note Length", ["note_%d" % k for k in (1, 2, 3, 4, 6, 8)], 294, y)
        out += row("Bass Draw", ["draw_normal", "draw_accent"], 604, y)
    else:
        out += row("Drum Rows", ["bank_0", "bank_1"], 8, y)
        out += row("Drum Draw", ["draw_soft", "draw_normal", "draw_accent"], 196, y)
        out.append(value("Meter", 500, y, 290, 48, 28.0, "horizontallyCentred verticallyCentred", colour="ffffd60a"))
    x = 808
    for cmd, param in (("copy", " Copy"), ("paste", " Paste"), ("riff", "s From Riff" if not bass else " From Riff"), ("clear", " Clear"), ("undo", " Undo")):
        w = Image.open(os.path.join(ASSETS, "cmd_%s_off.png" % cmd)).width
        if cmd == "paste":
            out.append(strip("paste ready", "paste_ready.png", 2, n + " Bar Copied", x, y, w, 48))
        out.append(button(n + param, "cmd_%s_on.png" % cmd, "seq_clear.png" if cmd == "paste" else "cmd_%s_off.png" % cmd, x, y, size=(w, 48)))
        x += w + 3
    return out


# Q-Links of the two pages, reading order (four columns of four)
QLINKS = {
    "DRUM SEQ": ["Drum Seq", "Drums", "Kick Tune", None, "Drum Length", "Attack", "Kit Tune", None,
                 "Drum Page", "Swing", "Snare Snap", None, "Meter", "Humanize", "Damping", "Count-In"],
    "BASS SEQ": ["Bass Seq", "Bass", "Bass Drive", None, "Bass Length", "Root", "Bass Tone", None,
                 "Bass Page", "Scale", "Bass Release", None, "Meter", "Swing", "Bass Sub", "Count-In"]}

plain_tab, plain_qlinks, plain_tui = G.tab_component, G.build_qlinks, G.build_tui


def tab_component(page, style, extra=()):
    if page.name in QLINKS:
        return G.component_definition([], sequencer(page.name == "BASS SEQ"), style["background"], bg_image=page.background)
    if page.name == "GENERATE":
        extra = list(extra) + generate()
    return plain_tab(page, style, extra)


def generate():
    """The main switch, and covers over everything it governs. A cover shows only while the switch is off; it takes the
    taps and answers with "off", so nothing under it can be moved and nothing starts by accident. Meter stays free: the
    step sequencers use it too."""
    h = P["Generate"].handle
    out = [button("Generate", "generate_on.png", "generate_off.png", *GEN_BUTTON[:2])]
    for k, rect in enumerate(GEN_COVERS):
        image = "cover_%d.png" % k
        out.append(G.entry("cover %d" % k, "Button", G.button_data(image, image, 0, 2), "%d %d %d %d" % rect, "No", "Show", "Always",
                           remap=[("Data", h)], invalidating=["IndexedEnabling/0/2/%s" % h]))
    out += row("Count-In", ["count_0", "count_1", "count_2"], COUNT_X, COUNT_Y)
    out += row("Count-In At", ["count_rec", "count_play"], COUNT_X, COUNT_Y + 54)
    return out


def with_qlinks(pages):
    out = []
    for p in pages:
        if p.name == "GENERATE":                                     # its first slot is the switch
            p = G.Page(p.name, [G.Control("knob", P["Generate"])] + p.controls[1:7] + [G.Control("knob", P["Count-In"])] + p.controls[8:11]
                       + [G.Control("knob", P["Count-In At"])] + p.controls[12:], p.background, p.art)
        if p.name in QLINKS:
            p = G.Page(p.name, [G.Control("knob", P[q]) if q else G.Control("empty") for q in QLINKS[p.name]], p.background)
        out.append(p)
    return out


# The MPC has six function keys. Two of them hold a second page: press the key again.
KEYS = [["PLAY"], ["GENERATE", "OWN RIFF"], ["DRUM SEQ"], ["BASS SEQ"], ["GUITAR", "RHYTHM"], ["TRIANGLE"]]
PLACE = {name: (k, s) for k, names in enumerate(KEYS) for s, name in enumerate(names)}


def put(pairs, **new):
    for i, (k, v) in enumerate(pairs):
        if k in new:
            pairs[i] = (k, new[k])


def get(pairs, key):
    return next(v for k, v in pairs if k == key)


def on_keys_tui(pages, *a, **k):
    tui = plain_tui([p if p.name == "GENERATE" else q for p, q in zip(pages, with_qlinks(pages))], *a, **k)
    # every parameter with a row of buttons needs the names of its steps, or the buttons select nothing
    strings = {p.handle: p.choices for p in P.values() if p.is_discrete}
    strings.update({P[n].handle: [str(i + 1) for i in range(10)] for n in ("Drum Page", "Bass Page")})
    put(get(tui, "pageData"), replacementStrings=[G.obj(("key", h), ("value", list(v))) for h, v in strings.items()])
    for tab in get(get(tui, "pageData"), "tabs"):
        key, sub = PLACE[get(tab, "tabName")]
        put(tab, fnKeyIndex=key, fnKeySubIndex=sub)
    return tui


def on_keys_qlinks(pages, *a, **k):
    q = plain_qlinks(with_qlinks(pages), *a, **k)
    for page, tab in zip(pages, get(get(q, "Screen Mode Q-Links"), "map")):
        key, sub = PLACE[page.name]
        put(tab, Tab=key + 1, SubTab=sub + 1)
    return q


G.tab_component = tab_component
G.build_tui = on_keys_tui
G.build_qlinks = on_keys_qlinks
plain_rects = G.qlink_rects


def qlink_rects(page, *a):
    if page.name in QLINKS:
        return []
    out = plain_rects(page, *a)
    if page.name == "GENERATE":                                      # the last column holds Meter and the count-in: all of it
        x, _, w, _ = out[3].split()
        _, y, _, h = out[1].split()
        out[3] = " ".join((x, y, w, h))
    return out


G.qlink_rects = qlink_rects

if __name__ == "__main__":
    shutil.rmtree(SKINS, ignore_errors=True)
    os.makedirs(SKINS)
    G.generate(PARAMS, os.path.join(HERE, "ui.json"), SKINS, assets_dir=ASSETS, kit_cache=os.path.join(HERE, "build"))
    for f in sorted(os.listdir(ASSETS)):
        if f.endswith(".png"):
            shutil.copy(os.path.join(ASSETS, f), SKINS)
    shutil.copytree(os.path.join(HERE, "browser_images"), os.path.join(SKINS, "browser_images"), dirs_exist_ok=True)
