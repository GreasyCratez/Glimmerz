"""panel_geom.py - where everything sits on Glimmerz's pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one
file, so the art, the hardware and the touch areas cannot drift apart. It needs only panel.py (the parameter contract).

The bake's camera is orthographic and tilted TILT degrees, so a rectangle on the panel stays a rectangle on the screen
and a point of the panel's top lands exactly where it is written here. Only things that stand up shift upwards, by
height * sin(TILT) * PPU pixels (a knob's cap: about 9 px).

The instrument: a panel that runs from sea teal to ink, between dark side cheeks, with aluminium knobs. Colour has a job:
coral is layer A, sand is layer B, aqua is everything the two share. The live macros wear coral caps.
Three kinds of page. "plain": four Q-Link columns, full height. "side": the big display on the left and three columns.
"top": the wide display across the top, four parts, each standing over the Q-Link column it belongs to.
"""
import math

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))    # a circle on the panel is this much flatter on the screen
PANEL_Z = 0.42                    # top of the panel over the chassis
CHEEK = 36                        # each side cheek, in screen pixels
KNOB = (0.33, 0.37)               # skirt radius and height, in units (1 unit = PPU pixels)
CAP = 0.56                        # the cap's radius, in skirt radii
SWEEP = 270.0                     # a knob's travel in degrees, centred on 12 o'clock

HEADER_Y = 32                     # centre line of the header print
COL_BOT = 620
TAB_H = 26                        # a column's header tab
WIN_H = 42                        # a read-out's glass
PAGES = [t[0] for t in panel.TABS]
MODE = {"GLIMMERZ": "side", "LAYER A": "top", "LAYER B": "top", "ARP": "side"}


def mode(page):
    return MODE.get(page, "plain")


def col_top(page):
    return 212 if mode(page) == "top" else 64


def rows(page):
    """(first cell's top, pitch, cell height)."""
    return (242, 94, 92) if mode(page) == "top" else (98, 129, 124)


def columns_x(page):
    """(x of the first column, column width, gap)."""
    return (470, 250, 8) if mode(page) == "side" else (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    row0, pitch, h = rows(page)
    x = x0 + (w + gap) * c
    return (x + 5, row0 + pitch * r, x + w - 5, row0 + pitch * r + h)


def parts(cell):
    """Where a cell's parts are: knob centre on the panel, the name's left-middle point, the read-out's glass."""
    x0, y0, x1, y1 = cell
    k, n, w = (49, 19, 36) if y1 - y0 < 100 else (66, 36, 56)
    return dict(knob=(x0 + 50, y0 + k), name=(x0 + 104, y0 + n), window=(x0 + 100, y0 + w, x1 - 5, y0 + w + WIN_H))


# ---- the displays ---------------------------------------------------------------------------------------------------
LIVE_FRAME = (44, 64, 462, COL_BOT)       # "side": its printed frame
SIDE_GLASS = (60, 100, 446, 606)
TOP_GLASS = (54, 74, 1226, 196)
SEG = [(60 + 300 * k, 78, 332 + 300 * k, 192) for k in range(4)]        # the wide display's four parts


def glass(page):
    return {"side": SIDE_GLASS, "top": TOP_GLASS}.get(mode(page))


# front page: a wave of each layer as a row of sixteen frames, and the line where it is being read
STACK = (354, 182)
STACK_AT = [(76, 140), (76, 394)]
STACK_NAME = [(76, 104), (76, 358)]       # the chip and the wave's name over it
DEPTH = (3.0, -6.4)                       # one frame behind another, in pixels
WAVE_H = 70                               # how tall a frame's wave may be
# layer pages: both oscillators' waves, small, and two rulers: the Frame knob's place and the live one
MINI = (262, 86)
MINI_AT = [(SEG[0][0] + 5, 106), (SEG[1][0] + 5, 106)]
MINI_DEPTH = (2.2, -2.9)
MINI_H = 38
RULER = (440, 30)
RULER_AT = [(SEG[2][0] + 96, 100), (SEG[2][0] + 96, 146)]
# ARP: the pattern
GRID = (354, 214)
GRID_AT = (76, 160)
LAMPS = (354, 16)
LAMPS_AT = (76, 382)

LIVE_TITLE = {"GLIMMERZ": "THE WAVES", "ARP": "PATTERN"}
SUBTITLE = {
    "GLIMMERZ": "waves with sixteen frames, always moving",
    "LAYER A": "two scanning oscillators", "LAYER B": "two scanning oscillators", "A FILTER": "filter and loudness", "B FILTER": "filter and loudness",
    "A MOD": "what moves layer A", "B MOD": "what moves layer B", "ARP": "32 patterns that can move the frames", "FX": "insert, space and tone", "PLAY": "playing",
}
NOTES = {
    "PLAY": [(3, "HOW IT WORKS", ["A wave is a row of sixteen", "frames. Frame sets where", "the sound starts, Scan Mod", "moves it from there.", "",
                                  "Scan on the first page", "moves all four at once.", "", "Wild moves whatever you", "patch it to: pick Wild", "Knob as a source.", "",
                                  "Arp Scan lets a pattern", "move the frames too."])],
}
NAMES = {"arpon": "ARP", "arppat": "PATTERN", "arpkeys": "ARP PLAYS", "arpadd": "ADD NOTE", "wheelvib": "WHEEL VIBRATO", "blend": "BLEND A-B", "fdep1": "INSERT DEPTH",
         "fdep2": "SPACE DEPTH", "fxroute": "ROUTE", "ka": "KEYS"}
PREFIX = ("A1 ", "A2 ", "B1 ", "B2 ", "A ", "B ", "Arp ", "Scan S", "Scan A", "Pitch S", "Pitch A", "Mod ", "Noise ", "LFO ", "Filter ", "Amp ", "Insert ", "Space ")
ICONS = {"alshape": "lshape", "blshape": "lshape", "aftype": "ftype", "bftype": "ftype"}
CORAL, SAND, AQUA = (240, 116, 90), (238, 212, 168), (104, 206, 196)


def tab_colour(page, column):
    if page in ("LAYER A", "A FILTER", "A MOD"): return CORAL
    if page in ("LAYER B", "B FILTER", "B MOD"): return SAND
    return CORAL if page == "GLIMMERZ" and column == 0 else AQUA


def cap_colour(page, column):
    """The knob's cap: coral for the five live macros, ink for the others."""
    return "live" if page == "GLIMMERZ" and column == 0 else "plain"


def short(page, i):
    """A cell's printed name drops the words its column or page already says."""
    id = panel.params[i][0]
    if id in NAMES:
        return NAMES[id]
    n = panel.params[i][1]
    if page == "PLAY":
        return n.upper()
    if id in ("avel", "bvel"):
        return "VELOCITY"
    for pre in PREFIX:
        if n.startswith(pre) and len(n) > len(pre):
            n = n[len(pre.split(" ")[0]) + 1:]
    return n.upper()


def columns(page):
    """[(caption, frame rectangle, [(parameter index, cell rectangle)])] for a page's Q-Link columns."""
    x0, w, gap = columns_x(page)
    out = []
    for c, (caption, ids) in enumerate(panel.pages[page]):
        x = x0 + (w + gap) * c
        out.append((caption, (x, col_top(page), x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    """Every knob cell of a page: (parameter index, cell rectangle)."""
    return [q for _, _, col in columns(page) for q in col]


def notes(page):
    """(frame rectangle, title, x, first baseline y, lines) for each block of notes; a note takes an empty column."""
    x0, w, gap = columns_x(page)
    out = []
    for c, title, lines in NOTES.get(page, []):
        assert c >= len(panel.pages[page])
        x = x0 + (w + gap) * c
        out.append(((x, col_top(page), x + w, COL_BOT), title, x + 16, col_top(page) + 58, lines))
    return out
