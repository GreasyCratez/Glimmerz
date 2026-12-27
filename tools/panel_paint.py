"""panel_paint.py - the print on Glimmerz's panel, one picture per page, drawn from code.

    python tools/panel_paint.py          writes tools/chassis/print_<page>.png (3 x screen pixels)

Pale ink on a panel that runs from sea teal at the top left to ink at the bottom right, like looking down into water: the
Greasy.wtf mark and the GLIMMERZ wordmark in the header, a thin frame with a coloured header tab round every Q-Link
column (coral: layer A and the live macros; sand: layer B; aqua: what they share), a ring of scale marks round every
knob, the names, the notes. Original lettering; no maker's marks but our own.
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
PANEL = (14, 44, 54)
INK = (232, 244, 242)         # the names
WHITE = (242, 250, 248)       # the header
SOFT = (168, 206, 204)        # notes and the page's description
RULE = (72, 122, 126)         # frames and the small scale marks
TICK = (188, 220, 216)        # the long scale marks
TABINK, TABDARK = (240, 250, 248), (10, 28, 36)      # letters on a tab
AMBER = (240, 116, 90)        # the accent: coral
OUT = os.path.join(HERE, "chassis")


def background():
    """Sea teal to ink along the diagonal, with a few very faint caustic lines of light near the top."""
    w, h = G.W * S // 4, G.H * S // 4
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = xx / w, yy / h
    t = np.clip(0.30 * u + 0.86 * v, 0, 1)
    stops = np.array([(26, 108, 112), (14, 66, 78), (10, 34, 48), (9, 22, 34)], np.float32)
    k = np.clip(t * 3, 0, 2.999); i = k.astype(int); f = (k - i)[..., None]
    rgb = stops[i] * (1 - f) + stops[i + 1] * f
    a = np.sin(u * 23 + 2.2 * np.sin(v * 9 + u * 6)) + np.sin(v * 19 - 2.6 * np.sin(u * 11 - v * 4))
    rgb += (np.exp(-(a / 0.10) ** 2) * (1 - v) ** 2 * 9)[..., None]
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")
    return im.resize((G.W * S, G.H * S), Image.BICUBIC)


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def text(d, x, y, s, size, fill=INK, anchor="lm", track=0.0, kind="semi"):
    """Text at screen pixel x, y. Returns its width in screen pixels."""
    f = font(size, kind)
    if not track:
        d.text((x * S, y * S), s, font=f, fill=fill, anchor=anchor)
        return f.getlength(s) / S
    w = sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def frame(d, box, title, tab):
    """A thin rounded frame; its title sits in a coloured tab at the top left."""
    x0, y0, x1, y1 = box
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=9 * S, outline=RULE, width=int(1.4 * S))
    f = font(19)
    w = sum(f.getlength(c) for c in title) / S + 1.8 * (len(title) - 1)
    d.rounded_rectangle([x0 * S, y0 * S, (x0 + w + 30) * S, (y0 + G.TAB_H) * S], radius=9 * S, fill=tab)
    d.rectangle([x0 * S, (y0 + 12) * S, (x0 + 12) * S, (y0 + G.TAB_H) * S], fill=tab)          # square where it meets the frame
    d.rectangle([(x0 + w + 18) * S, y0 * S, (x0 + w + 30) * S, (y0 + 12) * S], fill=tab)
    text(d, x0 + 15, y0 + G.TAB_H / 2.0 - 0.5, title, 19, ink_on(tab), "lm", 1.8)
    d.line([(x0 + w + 30) * S, (y0 + 0.7) * S, (x1 - 9) * S, (y0 + 0.7) * S], fill=tab, width=int(2.2 * S))     # the tab runs on as a line


def scale(d, x, y, bipolar, steps=0, tight=False):
    """Scale marks round a knob: eleven (the ends and the middle longer), or one per choice of a short list."""
    r = G.KNOB[0] * G.PPU
    n = steps if 2 <= steps <= 9 else 11
    for i in range(n):
        a = math.radians(-G.SWEEP / 2 + G.SWEEP * i / (n - 1))
        major = i in (0, n - 1) or (n % 2 == 1 and i == n // 2) or steps
        r0, r1 = r + (4 if tight else 5), r + ((9 if major else 7.5) if tight else (12 if major else 9.5))
        p = [(x + q * math.sin(a), y - q * math.cos(a)) for q in (r0, r1)]
        col = AMBER if bipolar and n % 2 == 1 and i == n // 2 else TICK if major else RULE
        d.line([(p[0][0] * S, p[0][1] * S), (p[1][0] * S, p[1][1] * S)], fill=col, width=int((2.2 if major else 1.5) * S))


def ink_on(c):
    return TABINK if 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2] < 130 else TABDARK


def wordmark(d, x, y):
    """GLIMMERZ: heavy, wide-set letters. Returns the right edge."""
    return x + text(d, x, y, "GLIMMERZ", 31, WHITE, "lm", 5.4, "black")


def header(im, d, page):
    gc_mark.stamp(im, 64 * S, int((G.HEADER_Y - 100 / gc_mark.ASPECT / 2) * S), 100 * S, WHITE)
    x = wordmark(d, 182, G.HEADER_Y - 1) + 22
    d.line([x * S, (G.HEADER_Y - 14) * S, x * S, (G.HEADER_Y + 14) * S], fill=RULE, width=int(1.4 * S))
    text(d, x + 20, G.HEADER_Y, G.SUBTITLE[page], 22, SOFT, "lm", 0.4, "medium")
    w = text(d, G.W - 74, G.HEADER_Y, page, 22, WHITE, "rm", 3.2)
    d.rounded_rectangle([(G.W - 74 - w - 30) * S, (G.HEADER_Y - 5) * S, (G.W - 74 - w - 14) * S, (G.HEADER_Y + 5) * S], radius=5 * S, fill=G.tab_colour(page, 0))
    d.line([44 * S, 57 * S, (G.W - 44) * S, 57 * S], fill=RULE, width=int(1.2 * S))


def paint(page):
    im = background()
    d = ImageDraw.Draw(im)
    header(im, d, page)
    for c, (caption, box, col) in enumerate(G.columns(page)):
        frame(d, box, caption, G.tab_colour(page, c))
    if G.mode(page) == "side":
        frame(d, G.LIVE_FRAME, G.LIVE_TITLE[page], G.tab_colour(page, -1))
    for i, cell in G.cells(page):
        p = G.parts(cell)
        par = panel.params[i]
        choices = len(par[7]) if par[6] == "choice" else 0
        scale(d, p["knob"][0], p["knob"][1], par[3] < 0, choices, cell[3] - cell[1] < 100)
        name = G.short(page, i)
        room, track, f = cell[2] - 4 - p["name"][0], 1.5, font(22)
        w = lambda: sum(f.getlength(c) for c in name) / S + track * (len(name) - 1)
        while w() > room and track > 0:
            track -= 0.25
        assert w() <= room, (page, name, w(), room)
        text(d, p["name"][0], p["name"][1], name, 22, INK, "lm", track)
    for box, title, x, y, lines in G.notes(page):
        frame(d, box, title, RULE)
        for line in lines:
            assert text(d, x, y, line, 22, SOFT, "lm", 0.2, "medium") <= box[2] - 10 - x, line
            y += 29
        assert y < G.COL_BOT + 10, (page, title)
    im.save(os.path.join(OUT, "print_%s.png" % page.lower().replace(" ", "")))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for page in G.PAGES:
        paint(page)
    print("print: %d pages" % len(G.PAGES))
