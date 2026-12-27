"""Glimmerz artwork that is not part of the rendered panel, drawn from code (Pillow + NumPy).

What shows in the big displays: each of the 24 waves as its row of sixteen frames, one behind another (from
build/waves.json, which the engine probe writes from the real tables), the line where a note is reading them, the rulers
of the layer pages and the 32 arpeggiator patterns. Also the small pictures of the choices in the read-outs and the
Sounds mode tile's background. The panel itself is tools/panel_paint.py + tools/render_plates.py.

Coral is layer A, sand is layer B, aqua is what they share; what moves is nearly white.
"""
import json
import math
from functools import lru_cache
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import panel
import panel_geom as G

HERE = Path(__file__).resolve().parent
import re

CORAL, SAND, AQUA = G.CORAL, G.SAND, G.AQUA
VALUE = (176, 240, 230)           # live values
HOT = (255, 252, 240)             # what moves
DEEP = (24, 62, 72)               # the faint grid, unlit lamps
SOFT = (120, 184, 182)            # captions
BOX = (8, 22, 30)                 # a picture's own patch of glass
WHITE = (244, 252, 250)


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def text(im, xy, s, size=24, col=VALUE, anchor="lm", kind="semi", track=0.0):
    d = ImageDraw.Draw(im)
    f = font(size, kind)
    if not track:
        d.text(xy, s, font=f, fill=col, anchor=anchor)
        return
    widths = [d.textlength(ch, font=f) for ch in s]
    total = sum(widths) + track * (len(s) - 1)
    x, y = xy
    x -= total / 2 if anchor[0] == "m" else total if anchor[0] == "r" else 0
    for ch, w in zip(s, widths):
        d.text((x, y), ch, font=f, fill=col, anchor="l" + anchor[1])
        x += w + track


def strip(frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames):
        im.paste(f, (0, i * h))
    return im


def canvas(size, s=4):
    w, h = size
    im = Image.new("RGBA", (w * s, h * s))
    return im, ImageDraw.Draw(im), s


def small(im, size):
    return im.resize(size, Image.LANCZOS)


def glow(im, radius, gain=1.0):
    """The picture with a soft halo of itself underneath."""
    halo = im.filter(ImageFilter.GaussianBlur(radius))
    if gain != 1.0:
        halo.putalpha(halo.getchannel("A").point(lambda v: min(255, int(v * gain))))
    out = Image.new("RGBA", im.size)
    out.alpha_composite(halo)
    out.alpha_composite(im)
    return out


# ---- the waves, as the engine built them ---------------------------------------------------------------------------
@lru_cache(None)
def waves():
    path = HERE.parent / "build" / "waves.json"
    if not path.exists():
        raise SystemExit("build/waves.json is missing: run the engine probe first (python tools/probe.py)")
    w = json.loads(path.read_text())
    assert len(w) == len(panel.WAVES)
    return w


def rgba(c, a=255):
    return tuple(c) + (a,)


def blend(a, b, t):
    return tuple(int(x + (y - x) * t) for x, y in zip(a, b))


def place(size, depth, k):
    """The left end of frame k's zero line inside a stack picture, and how wide a frame is."""
    w, h = size
    dx, dy = depth
    return 8 + dx * k, h - 10 + dy * k, w - 16 - abs(dx) * 15


def stack(k, size, depth, high, near, far, width):
    """Sixteen frames of wave k, the first in front: each hides the ones behind it."""
    w, h = size
    im, d, s = canvas(size, 3)
    frames = waves()[k]
    for f in range(15, -1, -1):
        x, y, wide = place(size, depth, f)
        ys = frames[f]
        lift = high * 0.26
        pts = [((x + wide * i / (len(ys) - 1.0)) * s, (y - lift - ys[i] * high * 0.62) * s) for i in range(len(ys))]
        col = blend(near, far, f / 15.0)
        d.polygon(pts + [((x + wide) * s, (y + 7) * s), (x * s, (y + 7) * s)], fill=rgba(blend(BOX, col, 0.10)))
        d.line(pts, fill=rgba(blend(BOX, col, 0.95 - 0.40 * f / 15.0)), width=int(width * s), joint="curve")
    return small(im, size)


def stack_strip(size, depth, high, width=1.6):
    return strip([stack(k, size, depth, high, (120, 236, 220), (64, 126, 190), width) for k in range(len(panel.WAVES))])


def reading_box(size, depth, high):
    """The part of a stack picture the reading line can be in: (top, height)."""
    top = place(size, depth, 15)[1] - high * 0.26 - 12
    return int(top), int(place(size, depth, 0)[1] - high * 0.26 + 12 - top)


def reading_strip(size, depth, high, colour, n=31):
    """The line where a note reads the row, at 31 places from the first frame to the last."""
    w = size[0]
    top, h = reading_box(size, depth, high)
    out = []
    for f in range(n):
        im, d, s = canvas((w, h), 3)
        x, y, wide = place(size, depth, 15.0 * f / (n - 1))
        y -= high * 0.26 + top
        d.line([x * s, y * s, (x + wide) * s, y * s], fill=rgba(colour), width=int(2.4 * s))
        r = 4.5 if high > 50 else 3.6
        for e in (x, x + wide):
            d.ellipse([(e - r) * s, (y - r) * s, (e + r) * s, (y + r) * s], fill=rgba(HOT), outline=rgba(colour), width=int(1.4 * s))
        out.append(glow(small(im, (w, h)), 2.5, 0.8))
    return strip(out)


def ruler_strip(colour, n=31):
    """Layer pages: the live place on a ruler."""
    w, h = G.RULER
    out = []
    for f in range(n):
        im, d, s = canvas((w, h))
        x = 12 + (w - 24) * f / (n - 1.0)
        d.rounded_rectangle([(x - 5) * s, 3 * s, (x + 5) * s, (h - 3) * s], radius=4 * s, fill=rgba(colour), outline=rgba(HOT), width=int(1.5 * s))
        out.append(glow(small(im, (w, h)), 2, 0.7))
    return strip(out)


def start_strip(n=41):
    """... and where the Frame knob puts the start: a hollow mark under it."""
    w, h = G.RULER
    out = []
    for f in range(n):
        im, d, s = canvas((w, h))
        x = 12 + (w - 24) * f / (n - 1.0)
        d.rounded_rectangle([(x - 9) * s, 1.5 * s, (x + 9) * s, (h - 1.5) * s], radius=5 * s, outline=rgba(VALUE), width=2 * s)
        out.append(small(im, (w, h)))
    return strip(out)


# ---- the arpeggiator's patterns, read from the engine's own table ---------------------------------------------------
@lru_cache(None)
def patterns():
    src = (HERE.parent / "src" / "gz_arp.h").read_text(encoding="utf8")
    rows = re.findall(r'\{"([^"]{16})", "([^"]{16})", "([^"]{16})", "([^"]{16})"\}', src)
    assert len(rows) == 24
    rules = []
    n = 4                                            # drawn for four held notes
    updown = [0, 1, 2, 3, 2, 1]
    for r in range(8):
        note = []
        for c in range(16):
            i = [c % n, n - 1 - c % n, updown[c % 6], [1, 3, 0, 2][c % n], [2, 0, 3, 1, 1, 3, 0, 2, 3, 1, 0, 2, 1, 0, 3, 2][c], "c",
                 0 if c % 2 == 0 else 1 + (c // 2) % 3, [0, 3, 1, 2][c % n]][r]
            note.append(str(i))
        rules.append(("".join(note), "9666" * 4, None, None))
    return rules + rows


def pattern_strip():
    """Sixteen steps from left to right, notes from low to high; how bright: how hard; the line under them: the frames' push."""
    w, h = G.GRID
    out = []
    rows, top, low = 8, 8, h - 50
    cw, ch = w / 16.0, (low - top) / float(rows)
    for note, push, scan, _ in patterns():
        im, d, s = canvas((w, h), 3)
        d.rounded_rectangle([0, 0, w * s - 1, h * s - 1], radius=6 * s, fill=rgba(BOX), outline=rgba(DEEP), width=s)
        for c in range(1, 16):
            d.line([c * cw * s, 4 * s, c * cw * s, (h - 4) * s], fill=rgba(DEEP if c % 4 else blend(DEEP, AQUA, 0.35)), width=s)
        d.line([4 * s, (low + 4) * s, (w - 4) * s, (low + 4) * s], fill=rgba(blend(DEEP, AQUA, 0.35)), width=s)
        for c, ch_ in enumerate(note):
            if ch_ in ".-":
                continue
            ties = 0
            while c + ties + 1 < 16 and note[c + ties + 1] == "-":
                ties += 1
            hard = (int(push[c]) if push[c].isdigit() else 7) / 9.0
            col = blend(blend(BOX, AQUA, 0.35), VALUE, hard)
            for r in ([0, 1, 2, 3] if ch_ == "c" else [int(ch_)] if ch_.isdigit() else [0, 1, 2, 3]):
                y = low - (r + 1) * ch
                box = [(c * cw + 3) * s, (y + 2.5) * s, ((c + 1 + ties) * cw - 3) * s, (y + ch - 2.5) * s]
                if ch_ == "r": d.rounded_rectangle(box, radius=3 * s, outline=rgba(blend(BOX, col, 0.75)), width=int(1.6 * s))      # any of them
                else: d.rounded_rectangle(box, radius=3 * s, fill=rgba(col))
        if scan:
            v = [None if q == "." else (int(q) if q.isdigit() else 5) for q in scan]
            pts = [((c + 0.5) * cw, low + 27 - (q - 4.5) * 3.6) for c, q in enumerate(v) if q is not None]
            d.line([(x * s, y * s) for x, y in pts], fill=rgba(CORAL), width=2 * s, joint="curve")
            for x, y in pts:
                d.ellipse([(x - 3.4) * s, (y - 3.4) * s, (x + 3.4) * s, (y + 3.4) * s], fill=rgba(CORAL))
        else:
            d.line([cw * 0.5 * s, (low + 27) * s, (w - cw * 0.5) * s, (low + 27) * s], fill=rgba(blend(BOX, CORAL, 0.5)), width=2 * s)
        out.append(small(im, (w, h)))
    return strip(out)


def lamp_strip():
    """The step the pattern is on. Frame 0: none."""
    w, h = G.LAMPS
    out = []
    for lit in range(17):
        im, d, s = canvas((w, h))
        for k in range(16):
            x = k * w / 16.0
            d.rounded_rectangle([(x + 3) * s, 3 * s, (x + w / 16.0 - 3) * s, (h - 3) * s], radius=4 * s, fill=rgba(HOT if k + 1 == lit else DEEP))
        out.append(small(im, (w, h)))
    return strip(out)


def chip(d, s, x, y, letter, colour, size=28):
    d.rounded_rectangle([x * s, y * s, (x + size) * s, (y + size) * s], radius=6 * s, fill=rgba(colour))
    d.text(((x + size / 2.0) * s, (y + size / 2.0 - 0.5) * s), letter, font=font(int(size * 0.82 * s), "bold"), fill=(10, 28, 36, 255), anchor="mm")


def field(page):
    """What is drawn on the display and never changes. Clear everywhere else: the glass is part of the plate."""
    x0, y0, x1, y1 = G.glass(page)
    w, h = x1 - x0, y1 - y0
    im, d, s = canvas((w, h), 3)
    P = lambda x, y: ((x - x0) * s, (y - y0) * s)
    def cap(x, y, t, anchor="lm", col=SOFT, size=22):
        d.text(P(x, y), t, font=font(size * s), fill=rgba(col), anchor=anchor)
    if page == "GLIMMERZ":
        for n, (x, y) in enumerate(G.STACK_NAME):
            chip(d, s, x - x0, y - y0 + 3, "AB"[n], (CORAL, SAND)[n])
            cap(430, y + 17, "OSC 1", "rm")
        d.line([P(70, 340), P(436, 340)], fill=rgba(DEEP), width=s)
    elif page in ("LAYER A", "LAYER B"):
        for k in (1, 2):
            x = 40 + 300 * k
            d.line([P(x, 82), P(x, 188)], fill=rgba(DEEP), width=s)
        for n in range(2):
            cap(G.SEG[n][2] - 4, 92, "OSC %d" % (n + 1), "rm")
            x, y = G.RULER_AT[n]
            cap(G.SEG[2][0] + 8, y + 15, "OSC %d" % (n + 1))
            d.rounded_rectangle([P(x + 6, y + 12), P(x + G.RULER[0] - 6, y + 18)], radius=3 * s, fill=rgba(DEEP))
            for k in range(16):
                q = x + 12 + (G.RULER[0] - 24) * k / 15.0
                d.line([P(q, y + 6), P(q, y + 24)], fill=rgba(blend(DEEP, SOFT, 0.35)), width=s)
        cap(G.RULER_AT[0][0] + 6, 88, "FIRST FRAME", size=20)
        cap(G.RULER_AT[0][0] + G.RULER[0] - 6, 88, "LAST FRAME", "rm", size=20)
    else:
        for (x, t) in ((78, "RATE"), (200, "RANGE"), (322, "SWING")):
            cap(x, 430, t)
        for (x, t) in ((78, "GATE"), (200, "HOLD"), (322, "PLAYS")):
            cap(x, 514, t)
        d.line([P(70, 412), P(436, 412)], fill=rgba(DEEP), width=s)
    return small(im, (w, h))


# ---- small pictures of the choices ------------------------------------------------------------------------------
def _rand(i):
    x = (i * 2654435761 + 12345) & 0xffffffff
    x ^= x >> 16; x = (x * 0x7feb352d) & 0xffffffff; x ^= x >> 15
    return (x & 0xffff) / 32767.5 - 1


def curve_icon(ys, size, colour, steps=False):
    s = 4
    im = Image.new("RGBA", (size * s, size * s))
    d = ImageDraw.Draw(im)
    n = len(ys)
    lo, hi = min(min(ys), 0), max(max(ys), 1e-6)
    pad = 8 * s
    pts = [(pad + i * (size * s - 2 * pad) / (n - 1), size * s - pad - (y - lo) / (hi - lo) * (size * s - 2 * pad)) for i, y in enumerate(ys)]
    if steps:
        pts = [q for a, b in zip(pts, pts[1:]) for q in (a, (b[0], a[1]))] + [pts[-1]]
    d.line(pts, fill=colour + (255,), width=int(2.2 * s), joint="curve")
    return im.resize((size, size), Image.Resampling.LANCZOS)


def icons(kind, size, colour):
    """A film strip of pictures, one per choice of the parameter `kind`."""
    m = 64
    if kind == "lshape":
        tri = lambda p: 4 * p if p < 0.25 else 2 - 4 * p if p < 0.75 else 4 * p - 4
        f = [curve_icon([tri(i / m) for i in range(m + 1)], size, colour),
             curve_icon([math.sin(2 * math.pi * i / m) for i in range(m + 1)], size, colour),
             curve_icon([2 * ((2 * i / m) % 1) - 1 for i in range(m + 1)], size, colour),
             curve_icon([1 - 2 * ((2 * i / m) % 1) for i in range(m + 1)], size, colour),
             curve_icon([1.0 if (2 * i / m) % 1 < 0.5 else -1.0 for i in range(m + 1)], size, colour),
             curve_icon([(1 - math.cos(math.pi * ((2 * i / m) % 1) / 1.0)) - 1 for i in range(m + 1)], size, colour),
             curve_icon([_rand(k + 3) for k in range(7)], size, colour, steps=True)]
    elif kind == "ftype":                   # how much gets through, low notes on the left
        def resp(t):
            out = []
            for i in range(m + 1):
                w = 2.0 ** ((i / m - 0.5) * 9)                      # frequency over cutoff
                lp1 = 1 / math.sqrt(1 + w * w)
                hp1 = w / math.sqrt(1 + w * w)
                g = [lp1 ** 4 * (1 + 0.5 * math.exp(-8 * math.log(w) ** 2)), lp1 ** 2, 4 * lp1 ** 2 * hp1 ** 2, hp1 ** 2][t]
                out.append(max(0.0, 1 + math.log10(max(g, 1e-4)) / 1.6))
            return out
        f = [curve_icon(resp(t), size, colour) for t in range(4)]
    else:                                   # a wave
        raise KeyError(kind)
    return strip(f)


# ---- the Sounds mode tile ------------------------------------------------------------------------------------------
def tile_art(w=810, h=330):
    """Background for the Sounds mode tile: one wave's frames receding over deep water, a coral line reading them."""
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    v = (yy / h)[:, :, None]
    a, b = (np.array(k, np.float32) for k in ((22, 104, 110), (8, 24, 38)))
    im = Image.fromarray(np.clip(a * (1 - v) + b * v, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    s = 2
    big = Image.new("RGBA", (w * s, h * s))
    d = ImageDraw.Draw(big)
    frames = waves()[panel.WAVES.index("Opener")]
    for f in range(15, -1, -1):
        y, x, wide = h - 24 - f * 17, -20 + f * 9, w + 40 - f * 18
        ys = frames[f]
        pts = [((x + wide * i / (len(ys) - 1.0)) * s, (y - ys[i] * 62) * s) for i in range(len(ys))]
        col = blend((130, 240, 224), (40, 120, 140), f / 15.0)
        d.polygon(pts + [((x + wide) * s, (y + 60) * s), (x * s, (y + 60) * s)], fill=rgba(blend((8, 26, 40), (20, 92, 100), f / 15.0)))
        d.line(pts, fill=rgba(CORAL if f == 5 else col), width=(7 if f == 5 else 3) * s, joint="curve")
    im.alpha_composite(glow(big.resize((w, h), Image.LANCZOS), 5, 0.6))
    return im.convert("RGB")
