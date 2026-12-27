"""One ordered contract for Glimmerz: the parameter list (order and ids are permanent once released), which page and
Q-Link column each parameter is on, and src/gz_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/gz_params.h and refreshes plugin.json
"""
import json, pathlib

VERSION = "0.1.0"
UID = "Glrz"
DESCRIPTION = ("Scanning-wave synthesizer in the manner of the late-1990s knob synths. A wave here is a row of sixteen "
               "frames, and everything can move the place where it is read: envelopes, LFO, noise, the wheel, your hand. "
               "Two layers of two scanning oscillators, each layer with its own resonant filter, three envelopes, LFO and "
               "noise generator; five live macros, a 32-pattern arpeggiator, an insert effect and a reverb. "
               "Eight notes, 56 programs.")
root = pathlib.Path(__file__).resolve().parents[1]

# The 24 scanning waves: sixteen frames each, built from formulas in src/gz_waves.h (the order there is this order).
WAVES = ["Tide", "Opener", "Pulsar", "Vowel Walk", "Choir Turn", "Bell Bloom", "Glasswork", "Comb Drift",
         "Octave Stair", "Hollow Fill", "Ripple", "Twin Peaks", "Reed Bend", "Tine Melt", "Organ Pull", "Fold",
         "Skew", "Prism", "Static Rise", "Robot Talk", "Metal Ladder", "Sub Swell", "Shatter", "Aurora"]
assert len(WAVES) == 24 and len(set(WAVES)) == 24
SOURCES = ["Off", "LFO", "Noise", "Mod Env", "Filter Env", "Amp Env", "Velocity", "Keys", "Wheel", "Pressure", "Wild Knob", "Random"]
FTYPES = ["Low 24", "Low 12", "Band", "High"]
LSHAPES = ["Triangle", "Sine", "Saw Up", "Saw Down", "Square", "Rise", "Steps"]
SYNC = ["Free", "4 Bars", "2 Bars", "1 Bar", "1/2", "1/4", "1/4 T", "1/8", "1/8 T", "1/16"]
VOICES = ["Mono", "Legato", "4", "6", "8"]
KEYMODES = ["Layer", "Split", "Touch", "Only A", "Only B"]
ONOFF = ["Off", "On"]
ARPKEYS = ["Both", "Layer A", "Layer B"]
PATTERNS = ["Up", "Down", "Up Down", "As Played", "Random", "Chord", "Pinwheel", "Outside In",
            "Root Pulse", "Gallop", "Skip Rope", "Offbeat", "Three Two", "Bounce", "Ladder", "Heartbeat",
            "Stutter", "Ghost Notes", "Octave Hop", "Fifth Hop", "Morse", "Broken", "Climb", "Fall",
            "Scan Up", "Scan Wave", "Pan March", "Trance Gate", "Tumble", "Sixes", "Raindrops", "Long Short"]
assert len(PATTERNS) == 32
ARATES = ["1/2", "1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"]
FXTYPES = ["Off", "Hall", "Room", "Plate", "Gated", "Echo", "Cross Echo", "Chorus", "Ensemble", "Flanger", "Phaser", "Tremolo", "Rotary",
           "Exciter", "Drive", "Ring"]
SPACES = ["Off", "Hall", "Room", "Plate", "Gated", "Echo", "Cross Echo"]

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def choice(id, name, opts, index=0):
    if isinstance(index, str):
        index = opts.index(index)
    add(id, name, index, 0, len(opts) - 1, "", "choice", opts)


def whole(id, name, val, lo, hi, unit=""):
    add(id, name, val, lo, hi, unit, "int")

def adsr(pre, name, a, d, s, r):
    add(pre + "atk", name + " Attack", a, 1, 10000, "ms", "log")
    add(pre + "dec", name + " Decay", d, 5, 15000, "ms", "log")
    add(pre + "sus", name + " Sustain", s)
    add(pre + "rel", name + " Release", r, 5, 15000, "ms", "log")


# Parameter 0 is the master volume: the MPC nudges parameter 0 on every load.
page("FX")
col("TONE")
add("volume", "Volume", -8, -40, 6, "dB", dec=1)
tone = slots
page("GLIMMERZ")
col("LIVE")                                         # the five macros move the whole sound at once
add("scan", "Scan", 0, -100, 100)                   # where every oscillator reads its frames
add("bright", "Bright", 0, -100, 100)               # both filters
add("shimmer", "Shimmer", 0, 0, 100)                # detune between all four oscillators
add("wash", "Wash", 0, -100, 100)                   # the insert effect, wetter or drier
live = slots
col("BLEND")
add("wild", "Wild", 0, 0, 100)                      # a modulation source of its own: patch it anywhere
add("blend", "Blend A-B", 0, -100, 100, "")
choice("keymode", "Key Mode", KEYMODES, 0)
whole("split", "Split Key", 60, 24, 96)
blend = slots

START = dict(a=("Opener", "Tide", 0, 0, -5, 5, 1800, 10, 40), b=("Bell Bloom", "Glasswork", 12, 12, -4, 4, 5000, 6, 20))
for L in "ab":
    U = L.upper()
    w1, w2, s1, s2, f1, f2, cut, res, fenv = START[L]
    page("LAYER " + U)
    for n, w, st, ft, fr in ((1, w1, s1, f1, 20), (2, w2, s2, f2, 45)):
        col("OSCILLATOR %d" % n)
        q = L + str(n)
        choice(q + "wave", "%s%d Wave" % (U, n), WAVES, w)
        add(q + "frame", "%s%d Frame" % (U, n), fr, 0, 100)
        whole(q + "semi", "%s%d Semi" % (U, n), st, -24, 24, "st")
        add(q + "fine", "%s%d Fine" % (U, n), ft, -50, 50, "ct", dec=1)
    col("SCAN MOD")
    choice(L + "ws1", U + " Scan Source 1", SOURCES, "Mod Env")
    add(L + "wa1", U + " Scan Amount 1", 35, -100, 100)
    choice(L + "ws2", U + " Scan Source 2", SOURCES, "LFO")
    add(L + "wa2", U + " Scan Amount 2", 0, -100, 100)
    col("MIX")
    add(L + "bal", U + " Balance 1-2", 0, -100, 100, "")
    add(L + "level", U + " Level", 80)
    add(L + "pan", U + " Pan", 0, -100, 100, "")
    add(L + "apart", U + " Apart", 40)              # oscillator 1 to one side, 2 to the other

    page(U + " FILTER")
    col("FILTER")
    choice(L + "ftype", U + " Filter Type", FTYPES, 0)
    add(L + "cut", U + " Cutoff", cut, 20, 20000, "Hz", "log")
    add(L + "res", U + " Resonance", res)
    add(L + "fkey", U + " Filter Keys", 30)
    col("FILTER MOD")
    add(L + "fenv", U + " Filter Env", fenv, -100, 100)
    choice(L + "fs", U + " Filter Source", SOURCES, "Velocity")
    add(L + "fa", U + " Filter Amount", 15, -100, 100)
    add(L + "fdrv", U + " Filter Drive", 0)
    col("FILTER ENV")
    adsr(L + "f", U + " Filter", 4, 1200, 35, 900)
    col("AMP ENV")
    adsr(L + "a", U + " Amp", 4, 1500, 80, 700)

    page(U + " MOD")
    col("MOD ENV")
    adsr(L + "m", U + " Mod", 900, 3000, 40, 1500)
    col("LFO")
    add(L + "lrate", U + " LFO Rate", 0.4 if L == "a" else 0.23, 0.02, 30, "Hz", "log", dec=2)
    choice(L + "lshape", U + " LFO Shape", LSHAPES, 0)
    choice(L + "lsync", U + " LFO Sync", SYNC, 0)
    add(L + "ldelay", U + " LFO Delay", 0, 0, 8000, "ms")
    col("NOISE")
    add(L + "nrate", U + " Noise Rate", 4, 0.1, 60, "Hz", "log", dec=1)
    choice(L + "nsync", U + " Noise Sync", SYNC, 0)
    add(L + "nsmooth", U + " Noise Smooth", 60)     # 0: jumps. 100: wanders
    add(L + "vel", U + " Velocity", 40)
    col("PITCH MOD")
    choice(L + "ps1", U + " Pitch Source 1", SOURCES, "LFO")
    add(L + "pa1", U + " Pitch Amount 1", 0, -100, 100)
    choice(L + "ps2", U + " Pitch Source 2", SOURCES, "Mod Env")
    add(L + "pa2", U + " Pitch Amount 2", 0, -100, 100)

page("ARP")
col("ARP")
choice("arpon", "Arp", ONOFF, 0)
choice("arppat", "Arp Pattern", PATTERNS, 0)
choice("arprate", "Arp Rate", ARATES, 5)
whole("arpoct", "Arp Range", 1, 1, 4, "oct")
arp = slots
col("FEEL")
add("arpgate", "Arp Gate", 55, 5, 150)
add("arpswing", "Arp Swing", 0, 0, 75)
add("arpaccent", "Arp Accent", 50)
add("arpscan", "Arp Scan", 0, -100, 100)            # how far the pattern moves the frames
col("KEYS")
choice("arphold", "Arp Hold", ONOFF, 0)
choice("arpkeys", "Arp Plays", ARPKEYS, 0)
whole("arpadd", "Arp Add", 0, 0, 12, "st")          # a second note this far above every step
add("arpchance", "Arp Chance", 100, 10, 100)

page("FX")
col("INSERT")
choice("ftype1", "Insert Type", FXTYPES, "Chorus")
add("ftime1", "Insert Time", 35)
add("ftone1", "Insert Tone", 60)
add("fmix1", "Insert Mix", 35)
col("SPACE")
choice("ftype2", "Space Type", SPACES, "Hall")
add("ftime2", "Space Time", 50)
add("ftone2", "Space Tone", 50)
add("fmix2", "Space Mix", 26)
col("COLOR")
add("fdep1", "Insert Depth", 50)
add("fdep2", "Space Depth", 50)
add("width", "Width", 110, 0, 200)
choice("fxroute", "FX Route", ["In Line", "Side By Side"], 0)
slots = tone
add("low", "Low", 0, -12, 12, "dB", dec=1)
add("mid", "Mid", 0, -12, 12, "dB", dec=1)
add("high", "High", 0, -12, 12, "dB", dec=1)
pages["FX"] = pages["FX"][1:] + [("TONE", tone[1:] + tone[:1])]

page("PLAY")
col("KEYS")
choice("voices", "Voices", VOICES, 4)
add("glide", "Glide", 0, 0, 3000, "ms")
whole("bend", "Bend", 2, 1, 12, "st")
whole("octave", "Octave", 0, -3, 3)
col("TOUCH")
add("wheelscan", "Wheel Scan", 40, -100, 100)
add("wheelvib", "Wheel Vibrato", 0)
add("presscan", "Press Scan", 0, -100, 100)
add("pressbright", "Press Bright", 20, -100, 100)
col("CHARACTER")
add("drift", "Drift", 15)
choice("phase", "Phase", ["Free", "Reset"], 0)
choice("smooth", "Frames", ["Stepped", "Smooth"], 1)     # Stepped: the sixteen frames switch instead of blending
add("grain", "Grain", 0)                                # reads the frames as coarse 8-bit tables

# Display parameters, appended after the sound: where the newest note reads its frames (A1, A2, B1, B2) and the arp's step.
page("LIVE")
col("LIVE")
for k in ("A1", "A2", "B1", "B2"):
    add("live" + k.lower(), "Live " + k, 0, 0, 1, "")
add("livestep", "Live Step", 0, 0, 1, "")

ID = {p[0]: i for i, p in enumerate(params)}
SOUND = ID["livea1"]     # number of sound parameters (programs set these)
# The front page: the live macros first, then the blend, then what a player reaches for.
pages["GLIMMERZ"] = [("LIVE", live), ("BLEND", blend), ("ARP", arp)]
TABS = [("GLIMMERZ", 0, 0), ("LAYER A", 1, 0), ("A FILTER", 1, 1), ("A MOD", 1, 2), ("LAYER B", 2, 0), ("B FILTER", 2, 1), ("B MOD", 2, 2),
        ("ARP", 3, 0), ("FX", 4, 0), ("PLAY", 5, 0)]
_on = {i for t in TABS for _, ids in pages[t[0]] for i in ids}
assert _on == set(range(SOUND)), [params[i][1] for i in set(range(SOUND)) - _on]
assert all(len(ids) <= 4 for t in TABS for _, ids in pages[t[0]])
assert len({p[1] for p in params}) == len(params), "two parameters share a name"


def generate():
    path = root / "plugin.json"
    p = json.loads(path.read_text())
    p.update(version=VERSION, uid=UID, category="Synth", url="https://greasy.wtf/cratez", description=DESCRIPTION, license="MIT")
    path.write_text(json.dumps(p, indent=2) + "\n")
    enum = ", ".join("k" + a[0] for a in params)
    counts = "constexpr int kSound = k%s, kWaves = %d;" % (params[SOUND][0], len(WAVES))
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace gz {", "enum Param { " + enum + ", Count };", counts,
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (id, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        a = '%s,%s,%s,""' % (lo, hi, v)          # no unit field: the MPC never shows it, others would show it twice
        if k in ("float", "log"):
            a += ",%d" % dec
        if k == "choice":
            a = "{" + ",".join(json.dumps(t) for t in c) + "}," + str(v)
        src.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, id, name, a))
    (root / "src/gz_params.h").write_text("\n".join(src + ["    default: return {};", "    }", "}",
                       "// Units, for Plugin::formatValue: they belong in the value's own text.",
                       "static const char* const kUnit[Count] = {%s};" % ", ".join(json.dumps(p[5]) for p in params), "}"]) + "\n")
    print("panel: %d parameters (%d sound + %d display), %d pages" % (len(params), SOUND, len(params) - SOUND, len(TABS)))


if __name__ == "__main__":
    generate()
