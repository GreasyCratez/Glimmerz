"""Glimmerz skin: the live parts on top of the rendered instrument.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview

The pages are 3D plates baked once with Blender (tools/panel_paint.py, then tools/render_plates.py -> tools/chassis/,
checked in). This script needs only Pillow + NumPy and writes skins/ (TUI.json, Q-Links.json, PNGs):

  knobs      the plate holds the knob; one film strip holds its engraved white pointer (handbook
             shared/knob_indent_line.py, copied into tools/)
  read-outs  the plate holds the dark glass; the live value is a Label on it, with a small picture of some choices
  GLIMMERZ   a wave of each layer as its sixteen frames, and the lines where the newest note reads them
  LAYER A/B  both oscillators' frames, small, and two rulers: where Frame starts (hollow) and the live place
  ARP        the pattern as a picture (32 of them), the step lamps and the main settings

Six function keys, every page in vertical Q-Link columns (top knob = top control); the page lists and the parameter
order come from tools/panel.py, every position from tools/panel_geom.py.
"""
import argparse, json, math, os, sys
from pathlib import Path
from PIL import Image, ImageDraw
here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import Obj, obj, entry, component_definition as comp, action, knob_filmstrip_data, overlay_component, \
    knob_overlay_data, dump_json
import art, panel, gc_mark                    # gc_mark: the Greasy.wtf mark is printed by panel_paint.py
import panel_geom as G
from knob_indent_line import indent_line_strip

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path); ap.add_argument("out", type=Path); ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)
P = json.loads(args.params.read_text())["params"]
assert len(P) == len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), "panel.py and the build disagree"
ID = panel.ID
CHASSIS = here / "chassis"
PTR = json.loads((CHASSIS / "pointer.json").read_text())
VALUE = art.VALUE                 # live values and the pictures of the choices
FOCUS = (120, 226, 214)            # a selected cell's outline
KNOB_BOX = 72                     # the pointer strip's frame: the whole knob is the drag area
POINTER_FRAMES = 101
VALUE_SIZE = 28
# what the previews show for the live pictures: a note sounding, a pattern on its seventh step
SHOW = {ID["livea1"]: 0.4, ID["livea2"]: 0.63, ID["liveb1"]: 0.7, ID["liveb2"]: 0.2, ID["livestep"]: 7 / 16.0}

def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])


def norm(i):
    return SHOW.get(i, P[i]["default"])


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff0c1c26")}
tabs, links, touch = [], [], []
ACTS = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
        action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def value_label(col, size, just="left"):
    return obj(("version", 1), ("textStyle", obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"),
               ("style", "SemiBold"), ("height", float(size)))), ("colour", argb(col)),
               ("justification", just + " verticallyCentred"), ("case", "Original"))), ("type", "Value"), ("handleName", "Data"))


def focus(w, h, col):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(col)),
                 ("backgroundInset", 1.), ("outlineThickness", 2.)), rect(0, 0, w, h), "No", "Show", "WhenFocussed")


def film(file, frames):
    return Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data")])


def picture(name, file, frames, i, x, y):
    """A film strip that shows a parameter (no touch)."""
    im = assets[file]
    w, h = im.width, im.height // frames
    kids.append(entry(name, "Image", film(file, frames), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(file, frames, norm(i)), (int(x), int(y)))


def pointer_strip():
    """The cap's white line, turning in the plate's own tilt. One strip serves every knob: the camera is orthographic."""
    c = KNOB_BOX / 2.0
    return indent_line_strip(KNOB_BOX, POINTER_FRAMES, (c, c + PTR["dy"]), (PTR["rx"], 0), (0, -PTR["ry"]), sweep=G.SWEEP,
                             rho=(0.16, 0.95), width=0.19, depth=1.0, paint=(250, 250, 246))


def live_text(x, y, w, h, s, size, col, just="left"):
    """Preview only: roughly what the MPC's own value label will show."""
    ax = x if just == "left" else x + w if just == "right" else x + w / 2.0
    ImageDraw.Draw(fg).text((ax, y + h / 2), s, font=art.font(int(round(size * .72)), "bold"), fill=col,
                            anchor={"left": "l", "right": "r"}.get(just, "m") + "m")


def live(name, i, x, y, w, h, size=24, just="left"):
    """A parameter's value as text on the big display (no touch)."""
    key = "live %d %d %d %s" % (w, h, size, just)
    if key not in defs:
        defs[key] = comp([], [entry("value", "Label", value_label(VALUE, size, just), rect(0, 0, w, h), "No", "Show", "Always")], "00000000",
                         ignore_mouse=True)
    kids.append(entry(name, key, obj(("version", 1), ("handleName", "Data")), rect(x, y, w, h), "No", "Show", "Always",
                      remap=[("Data", handle(i))]))
    live_text(x, y, w, h, P[i]["display"], size, VALUE, just)


def cell(i, q):
    """One knob with its live value: the whole cell selects its Q-Link column, the knob's own box turns it."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    kind = G.ICONS.get(panel.params[i][0])
    file = asset("pointer.png", pointer_strip)
    text_w = wx1 - wx0 - 14 - (48 if kind else 0)
    key = "cell %d %d %d" % (w, h, text_w)
    if key not in defs:
        defs[key] = comp(ACTS, [focus(w, h, FOCUS),
                                entry("knob", "Knob", knob_filmstrip_data(file, POINTER_FRAMES),
                                      rect(kx - x0 - KNOB_BOX / 2, ky - y0 - KNOB_BOX / 2, KNOB_BOX, KNOB_BOX), "No", "Show", "Always"),
                                entry("value", "Label", value_label(VALUE, VALUE_SIZE), rect(wx0 - x0 + 9, wy0 - y0, text_w, wy1 - wy0),
                                      "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x0, y0, w, h), "Yes", "Hide", "Always",
                      remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    live_text(wx0 + 9, wy0, text_w, wy1 - wy0, P[i]["display"], VALUE_SIZE, VALUE)
    fg.alpha_composite(frame_of(file, POINTER_FRAMES, norm(i)), (int(kx - KNOB_BOX / 2), int(ky - KNOB_BOX / 2)))
    if kind:                                                    # a picture of the choice, at the right end of its read-out
        n = len(panel.params[i][7])
        file2 = asset("icon_%s.png" % kind, lambda: art.icons(kind, 36, VALUE))
        picture(P[i]["name"] + " icon", file2, n, i, wx1 - assets[file2].width - 4, wy0 + (wy1 - wy0 - 36) // 2)


# ---- page plumbing -------------------------------------------------------------------------------------------
def begin(name):
    global bg, fg, kids
    bg = Image.open(CHASSIS / ("plate_%s.png" % name.lower().replace(" ", ""))).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    _, key, sub = panel.TABS[num]
    assert panel.TABS[num][0] == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", key), ("fnKeySubIndex", sub),
                    ("componentDefinition", comp([], kids, "ff0c1c26", bg_image=file)), ("qlinkBoundsData", boxes)))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy(); im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%02d-%s.png" % (num + 1, name)))
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(60, 200, 110), width=2)
    im.convert("RGB").save(args.preview / ("%02d-%s (Q-Link frames).png" % (num + 1, name)))


def display(name):
    """What moves on the big display of a page."""
    colours = dict(a=art.CORAL, b=art.SAND)
    if name == "GLIMMERZ":
        rows = asset("stack.png", lambda: art.stack_strip(G.STACK, G.DEPTH, G.WAVE_H))
        for n, L in enumerate("ab"):
            nx, ny = G.STACK_NAME[n]
            live("wave name %s" % L, ID[L + "1wave"], nx + 38, ny, 220, 34, 28)
            picture("frames %s" % L, rows, len(panel.WAVES), ID[L + "1wave"], *G.STACK_AT[n])
            line = asset("read_%s.png" % L, lambda: art.reading_strip(G.STACK, G.DEPTH, G.WAVE_H, colours[L]))
            picture("reading %s" % L, line, 31, ID["live%s1" % L], G.STACK_AT[n][0], G.STACK_AT[n][1] + art.reading_box(G.STACK, G.DEPTH, G.WAVE_H)[0])
    elif name.startswith("LAYER"):
        L = name[-1].lower()
        rows = asset("stack_small.png", lambda: art.stack_strip(G.MINI, G.MINI_DEPTH, G.MINI_H, 1.3))
        line = asset("read_small_%s.png" % L, lambda: art.reading_strip(G.MINI, G.MINI_DEPTH, G.MINI_H, colours[L]))
        start, now = asset("ruler_start.png", art.start_strip), asset("ruler_%s.png" % L, lambda: art.ruler_strip(colours[L]))
        for n in range(2):
            q = "%s%d" % (L, n + 1)
            live("wave name %d" % (n + 1), ID[q + "wave"], G.SEG[n][0] + 6, 76, 190, 32, 24)
            picture("frames %d" % (n + 1), rows, len(panel.WAVES), ID[q + "wave"], *G.MINI_AT[n])
            picture("reading %d" % (n + 1), line, 31, ID["live" + q], G.MINI_AT[n][0], G.MINI_AT[n][1] + art.reading_box(G.MINI, G.MINI_DEPTH, G.MINI_H)[0])
            picture("start %d" % (n + 1), start, 41, ID[q + "frame"], *G.RULER_AT[n])
            picture("place %d" % (n + 1), now, 31, ID["live" + q], *G.RULER_AT[n])
    else:
        live("pattern name", ID["arppat"], 78, 112, 340, 42, 34)
        picture("pattern", asset("patterns.png", art.pattern_strip), len(panel.PATTERNS), ID["arppat"], *G.GRID_AT)
        picture("step", asset("steps.png", art.lamp_strip), 17, ID["livestep"], *G.LAMPS_AT)
        for x, y, k in ((78, 446, "arprate"), (200, 446, "arpoct"), (322, 446, "arpswing"), (78, 530, "arpgate"), (200, 530, "arphold"), (322, 530, "arpkeys")):
            live(k, ID[k], x, y, 114, 38, 28)


def page(name):
    begin(name)
    if G.glass(name):
        bg.alpha_composite(art.field(name), G.glass(name)[:2])
        display(name)
    row0, pitch, high = G.rows(name)
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), col in G.columns(name):
        for i, q in col:
            cell(i, q)
        groups.append([i for i, _ in col])
        boxes.append(rect(fx0 + 3, row0 - 2, fx1 - fx0 - 6, pitch * (len(col) - 1) + high + 4))
    finish(name, groups, boxes)


for name in G.PAGES:
    page(name)
art.tile_art().save(args.params.parent / "tile_art.png")

# The 16 knobs in the MPC's Program mode: the live macros, the blend, the filters, the arpeggiator.
PROGRAM_MODE = [["scan", "bright", "shimmer", "wash"], ["wild", "blend", "keymode", "split"],
                ["arpon", "arppat", "arprate", "arpoct"]]          # the same as the first page (house rule)

# ---- checks ---------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]; tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
placed = {n for _, n, *_ in touch}
missing = [p[1] for p in panel.params[:panel.SOUND] if p[1] not in placed]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
print("skin: %d images, film strips and pictures unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * 1280 * 628 * 4 / 1e6))
strings = [obj(("key", handle(p["index"])), ("value", p["choices"])) for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(("version", 1), ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions",
          [obj(("key", k), ("value", v)) for k, v in defs.items()]))), ("replacementStrings", strings), ("info", info), ("tabs", tabs))
q = obj(("version", 4), ("info", info), ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
        ("Program Mode Q-Links", qmap([[ID[k] for k in col] for col in PROGRAM_MODE])))
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf8")
