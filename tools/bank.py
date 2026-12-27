"""Glimmerz factory programs: the source of truth. Writes src/gz_bank.h.

    python tools/bank.py            write the header (uses tools/bank_levels.json when it is there)
    python tools/bank.py --level    read build/levels.txt (written by the probe) and store a Volume for every program
                                    so they all play at about the same loudness, then write the header

A program is a name plus the parameters that differ from the defaults (ids from tools/panel.py; a choice may be given
by its name). Names are moods and plain words, never brands or artists.
"""
import json, sys, pathlib
import panel

root = pathlib.Path(__file__).resolve().parents[1]
TARGET_DB = -19.0       # RMS of the probe's four-note chord (or its one bass note) over three seconds
PEAK_MAX = 0.62         # ... but never a peak above this


def P(name, *parts, **kw):
    v = {}
    for part in parts + (kw,):
        for k, x in part.items():
            assert k in panel.ID, (name, k)
            p = panel.params[panel.ID[k]]
            if isinstance(x, str):
                assert p[6] == "choice" and x in p[7], (name, k, x)
                x = p[7].index(x)
            v[k] = x
    return name, v


def W(L, w1, f1, w2=None, f2=30, semi=(0, 0), fine=(-5, 5), bal=0, level=80, scan=None, scan2=None, apart=40, pan=0):
    """Layer L: two waves with their frames, tuning, balance, level and what moves the frames."""
    d = {L + "1wave": w1, L + "1frame": f1, L + "2wave": w2 or w1, L + "2frame": f2, L + "1semi": semi[0], L + "2semi": semi[1],
         L + "1fine": fine[0], L + "2fine": fine[1], L + "bal": bal, L + "level": level, L + "apart": apart, L + "pan": pan}
    for i, m in enumerate((scan, scan2), 1):
        d["%sws%d" % (L, i)], d["%swa%d" % (L, i)] = m or ("Off", 0)
    return d


def F(L, cut, res=10, env=0, type="Low 24", key=30, src="Velocity", amt=12, drive=0, adsr=None):
    d = {L + "cut": cut, L + "res": res, L + "fenv": env, L + "ftype": type, L + "fkey": key, L + "fs": src, L + "fa": amt, L + "fdrv": drive}
    return dict(d, **(E(L + "f", *adsr) if adsr else {}))


def E(pre, a, d, s, r):
    return {pre + "atk": a, pre + "dec": d, pre + "sus": s, pre + "rel": r}


def A(L, a, d, s, r, vel=40): return dict(E(L + "a", a, d, s, r), **{L + "vel": vel})
def M(L, a, d, s, r): return E(L + "m", a, d, s, r)
def LFO(L, rate, shape="Triangle", sync="Free", delay=0): return {L + "lrate": rate, L + "lshape": shape, L + "lsync": sync, L + "ldelay": delay}
def N(L, rate, smooth=60, sync="Free"): return {L + "nrate": rate, L + "nsmooth": smooth, L + "nsync": sync}
def PM(L, s1, a1, s2="Off", a2=0): return {L + "ps1": s1, L + "pa1": a1, L + "ps2": s2, L + "pa2": a2}
def ARP(pattern, rate="1/16", oct=1, gate=55, swing=0, accent=50, scan=0, **kw):
    return dict(arpon="On", arppat=pattern, arprate=rate, arpoct=oct, arpgate=gate, arpswing=swing, arpaccent=accent, arpscan=scan, **kw)
def INS(type, time=35, tone=60, mix=35, depth=50): return dict(ftype1=type, ftime1=time, ftone1=tone, fmix1=mix, fdep1=depth)
def SPC(type, time=50, tone=50, mix=26, depth=50): return dict(ftype2=type, ftime2=time, ftone2=tone, fmix2=mix, fdep2=depth)


def PAD(L, a=600, r=2500, s=85): return A(L, a, 3000, s, r, 25)
def KEYS(L, d=2600, r=500, s=0): return A(L, 2, d, s, r, 65)
def PLUCK(L, d=900, r=600): return A(L, 1, d, 0, r, 60)
def HOLD(L, r=250, s=90): return A(L, 3, 800, s, r, 35)
VIB = ("LFO", 5)
HALL, BIG, ROOM = SPC("Hall", 50, 50, 26), SPC("Hall", 78, 55, 38, 60), SPC("Room", 40, 50, 14)
PLATE, ECHO, CROSS, NONE = SPC("Plate", 45, 60, 22), SPC("Echo", 70, 50, 24, 40), SPC("Cross Echo", 70, 50, 26, 45), SPC("Off", mix=0)
CHO, ENS, DRY = INS("Chorus"), INS("Ensemble", 40, 60, 45), INS("Off", mix=0)
A_ONLY, B_ONLY = dict(keymode="Only A"), dict(keymode="Only B")
MONO, LEG = dict(voices="Mono"), dict(voices="Legato", glide=70)

PROGRAMS = [
    # ---- 1-8: calling cards ----
    P("First Glimmer", W("a", "Opener", 12, "Tide", 30, scan=("Mod Env", 45), scan2=("LFO", 8)), W("b", "Glasswork", 10, "Bell Bloom", 25, semi=(12, 12), level=52,
      scan=("LFO", 38), scan2=("Noise", 10)), F("a", 2200, 12, 14), F("b", 7000, 4), PAD("a", 350), PAD("b", 900), M("a", 1800, 4000, 45, 2500), LFO("a", 0.21), LFO("b", 0.13),
      CHO, BIG),
    P("Coral Steps", W("a", "Pulsar", 20, "Tine Melt", 15, semi=(0, 12), scan=("Mod Env", 40)), W("b", "Aurora", 20, "Glasswork", 40, semi=(0, 12), level=40, scan=("LFO", 40)),
      F("a", 1500, 22, 34, adsr=(1, 380, 10, 300)), PLUCK("a", 700, 450), PAD("b", 900), F("b", 4000, 6), M("a", 1, 500, 0, 400), ARP("Ladder", scan=45), arpkeys="Layer A",
      **dict(INS("Echo", 70, 45, 26, 40), **HALL)),
    P("Undertow", W("a", "Sub Swell", 20, "Opener", 10, semi=(-12, -12), bal=-10, scan=("Filter Env", 45), apart=0), F("a", 420, 24, 40, drive=30, adsr=(2, 420, 20, 200)),
      HOLD("a", 140), A_ONLY, MONO, DRY, ROOM, width=100),
    P("Turning Choir", W("a", "Choir Turn", 5, "Choir Turn", 60, scan=("LFO", 48)), W("b", "Vowel Walk", 40, "Tide", 25, semi=(12, 0), level=44, scan=("Noise", 30)),
      F("a", 5200, 4), F("b", 2600, 6), PAD("a", 500), PAD("b", 1200), LFO("a", 0.12, "Sine"), N("b", 0.7, 100), PM("a", "LFO", 0, "Random", 3), ENS, BIG),
    P("Lead Lantern", W("a", "Fold", 18, "Opener", 45, scan=("Wheel", 60), scan2=("Mod Env", 25)), F("a", 3600, 18, 14, drive=25), HOLD("a", 220), A_ONLY, LEG, LFO("a", 5.4, "Sine", delay=500),
      PM("a", "LFO", 14), M("a", 60, 900, 40, 400), DRY, CROSS, wheelscan=0, wheelvib=30),
    P("Glass Harbour", W("a", "Bell Bloom", 60, "Tine Melt", 5, semi=(0, 12), scan=("Mod Env", -50)), W("b", "Aurora", 25, "Prism", 20, level=40, scan=("LFO", 35)), KEYS("a", 3800, 1400),
      PAD("b", 1200), F("a", 6800, 2, 8), F("b", 3000, 8), M("a", 1, 2200, 0, 1200), CHO, HALL),
    P("Tin Robots", W("a", "Robot Talk", 0, "Robot Talk", 50, scan=("Noise", 60)), W("b", "Metal Ladder", 20, level=50, scan=("LFO", 40)), N("a", 4, 0, "1/8"), LFO("b", 2, "Steps", "1/16"),
      F("a", 5200, 10), F("b", 3400, 20, type="Band"), HOLD("a"), HOLD("b"), INS("Phaser", 40, 50, 40), ECHO),
    P("Slow Tide", W("a", "Tide", 10, "Tide", 22, semi=(0, -12), scan=("LFO", 35), scan2=("Mod Env", 30)), W("b", "Octave Stair", 10, "Glasswork", 60, level=36, scan=("LFO", 45)),
      F("a", 5000, 6), F("b", 6000, 2), PAD("a", 1400, 4500), PAD("b", 2200, 5000), M("a", 5000, 8000, 60, 4000), LFO("a", 0.08, "Sine"), LFO("b", 0.05, "Sine"), CHO, BIG),

    # ---- 9-22: pads and moving things ----
    P("Velvet Rain", W("a", "Hollow Fill", 10, "Hollow Fill", 40, scan=("LFO", 25)), W("b", "Bell Bloom", 30, "Glasswork", 30, semi=(12, 24), level=36, scan=("Noise", 60)), N("b", 7, 10, "1/8"),
      F("a", 1500, 10, 10), F("b", 6500, 2), PAD("a"), PAD("b", 1500), ENS, BIG),
    P("Copper Sky", W("a", "Opener", 5, "Opener", 25, scan=("Mod Env", 60)), W("b", "Reed Bend", 20, "Tide", 30, semi=(-12, 0), level=62, scan=("LFO", 22)), F("a", 3000, 14, 18),
      F("b", 1200, 8, 12), PAD("a", 700), PAD("b", 900), M("a", 3000, 5000, 35, 3000), CHO, HALL),
    P("Ghost Vowels", W("a", "Vowel Walk", 10, "Vowel Walk", 45, scan=("Noise", 55)), W("b", "Static Rise", 15, "Choir Turn", 30, level=44, scan=("LFO", 25)), N("a", 1.4, 100), F("a", 4200, 6),
      F("b", 2600, 12, type="Low 12"), PAD("a", 400), PAD("b", 1500), ENS, BIG, width=140),
    P("Night Ferry", W("a", "Sub Swell", 30, "Ripple", 20, semi=(-12, 0), scan=("LFO", 30)), W("b", "Aurora", 10, "Aurora", 60, level=56, scan=("Mod Env", 40)), F("a", 900, 14, 10), F("b", 2400, 16),
      LFO("a", 0.09), M("b", 6000, 6000, 40, 4000), PAD("a", 900, 4000), PAD("b", 2000, 5000), INS("Flanger", 20, 50, 30), BIG),
    P("Paper Aurora", W("a", "Aurora", 5, "Prism", 30, semi=(0, 12), scan=("LFO", 50), scan2=("Random", 15)), W("b", "Organ Pull", 25, "Tide", 20, level=50, scan=("Mod Env", 35)), LFO("a", 0.17, "Sine"),
      F("a", 6000, 4), F("b", 1800, 8, 10), PAD("a", 600), PAD("b", 700), CHO, HALL),
    P("Deep Field", W("a", "Metal Ladder", 5, "Octave Stair", 10, scan=("LFO", 60)), W("b", "Sub Swell", 10, semi=(-24, -12), level=70, scan=("LFO", 30)), F("a", 2800, 20), F("b", 500, 10),
      LFO("a", 0.06, "Sine"), LFO("b", 0.11), PAD("a", 2500, 6000), PAD("b", 1500, 5000), CROSS, INS("Hall", 70, 45, 34)),
    P("Bellows", W("a", "Reed Bend", 25, "Organ Pull", 40, fine=(-9, 9), scan=("LFO", 18)), W("b", "Reed Bend", 60, "Pulsar", 20, semi=(12, 0), level=44, scan=("Pressure", 40)), LFO("a", 0.4, "Sine"),
      F("a", 2800, 5, 6), F("b", 3800, 5), A("a", 90, 1000, 90, 300, 20), A("b", 160, 1000, 85, 350, 20), CHO, ROOM),
    P("Snow Static", W("a", "Static Rise", 10, "Static Rise", 40, scan=("LFO", 40)), W("b", "Bell Bloom", 15, semi=(12, 12), level=48, scan=("Noise", 40)), N("b", 3, 100), F("a", 1800, 18, type="Band"),
      F("b", 6000, 3), PAD("a", 1000), PAD("b", 900), BIG, DRY, width=150),
    P("Halo Machine", W("a", "Comb Drift", 10, "Comb Drift", 50, scan=("LFO", 60)), W("b", "Tide", 35, semi=(-12, -12), level=54, scan=("Mod Env", 20)), LFO("a", 0.3), F("a", 5000, 8), F("b", 1100, 12, 14),
      PAD("a", 300), PAD("b", 500), INS("Phaser", 25, 55, 45), HALL),
    P("Amber Drift", W("a", "Skew", 15, "Fold", 12, scan=("LFO", 25), scan2=("Mod Env", 20)), W("b", "Tide", 24, semi=(-12, 0), level=60, scan=("LFO", 12)), F("a", 2200, 6, 10), F("b", 1500, 6),
      PAD("a", 260, 1600), PAD("b", 400, 1800), ENS, HALL, drift=55),
    P("Sea Glass", W("a", "Glasswork", 0, "Glasswork", 55, semi=(0, 7), scan=("LFO", 70)), W("b", "Tine Melt", 20, "Tide", 15, level=56, scan=("Mod Env", 30)), LFO("a", 0.07, "Triangle"), F("a", 8000, 2),
      F("b", 1700, 6), PAD("a", 700), PAD("b", 500), CHO, BIG),
    P("Gatekeeper", W("a", "Opener", 30, "Tide", 60, fine=(-9, 9), scan=("LFO", 25)), W("b", "Pulsar", 30, semi=(12, 0), level=52, scan=("LFO", 30)), F("a", 4200, 12), F("b", 5200, 8), HOLD("a", 200),
      HOLD("b", 200), INS("Gated", 60, 60, 40), CROSS, ARP("Trance Gate", gate=70, scan=30)),
    P("Two Moons", W("a", "Twin Peaks", 10, "Twin Peaks", 70, scan=("LFO", 60)), W("b", "Twin Peaks", 50, semi=(-12, -12), level=60, scan=("LFO", -50)), LFO("a", 0.14), LFO("b", 0.1), F("a", 5200, 5),
      F("b", 1400, 10), PAD("a", 900), PAD("b", 700), CHO, HALL),
    P("Weather Front", W("a", "Shatter", 40, "Static Rise", 30, scan=("LFO", 40)), W("b", "Metal Ladder", 30, "Tide", 20, level=52, scan=("Noise", 45)), LFO("a", 0.11, "Rise"), N("b", 0.5, 100),
      F("a", 1200, 24, 0, src="LFO", amt=30), F("b", 2000, 14), PAD("a", 1800, 4500), PAD("b", 1300, 4000), INS("Phaser", 20, 45, 35), BIG),

    # ---- 23-32: keys and bells ----
    P("Tidepool Keys", W("a", "Tine Melt", 25, "Tine Melt", 5, semi=(0, 0), scan=("Velocity", 40), scan2=("Mod Env", 25)), F("a", 4200, 3, 12), KEYS("a", 3200, 380), A_ONLY, M("a", 1, 500, 0, 300), CHO, ROOM),
    P("Bright Lobby", W("a", "Bell Bloom", 35, "Hollow Fill", 20, scan=("Mod Env", 45)), W("b", "Glasswork", 40, semi=(12, 12), level=30, scan=("Random", 30)), F("a", 5600, 4, 16), KEYS("a", 2600), KEYS("b", 1800),
      M("a", 1, 900, 0, 400), CHO, HALL),
    P("Marble Run", W("a", "Octave Stair", 20, "Bell Bloom", 20, semi=(0, 12), scan=("Random", 40)), F("a", 7000, 2), PLUCK("a", 800, 700), A_ONLY, DRY, CROSS),
    P("Night Organ", W("a", "Organ Pull", 45, "Organ Pull", 70, fine=(0, 3), scan=("Wheel", 50)), F("a", 5200, 2, drive=20, src="Off", amt=0), A("a", 3, 300, 100, 60, 0), A_ONLY, INS("Rotary", 70, 55, 100, 60),
      ROOM, wheelscan=0),
    P("Clay Chimes", W("a", "Prism", 15, "Bell Bloom", 50, semi=(12, 0), fine=(0, 11), scan=("Mod Env", -30)), F("a", 5200, 6), KEYS("a", 4200, 2600), A_ONLY, M("a", 1, 1500, 0, 1000), DRY, BIG),
    P("Soft Mallet", W("a", "Tine Melt", 0, "Sub Swell", 20, scan=("Velocity", 25)), W("b", "Aurora", 20, level=26, scan=("LFO", 30)), F("a", 2400, 2, 14), F("b", 2200, 8), KEYS("a", 1500, 500), PAD("b", 500, 1500), CHO, HALL),
    P("Harp Of Wires", W("a", "Comb Drift", 40, "Ripple", 50, semi=(0, 12), scan=("Mod Env", 45)), F("a", 3600, 10, 26, adsr=(1, 700, 0, 500)), KEYS("a", 2200, 1200), A_ONLY, M("a", 1, 1000, 0, 700), CHO, PLATE),
    P("Split Decision", W("a", "Sub Swell", 45, "Tide", 30, semi=(0, -12), scan=("Filter Env", 25), apart=0), F("a", 600, 18, 30, drive=20, adsr=(1, 420, 15, 200)), HOLD("a", 140), W("b", "Tine Melt", 25, "Bell Bloom", 30,
      semi=(0, 12), level=84, scan=("Velocity", 30)), F("b", 5200, 3), KEYS("b", 2800), ROOM, dict(keymode="Split", split=54), CHO),
    P("Touch Paper", W("a", "Tide", 18, "Hollow Fill", 10, scan=("LFO", 12)), W("b", "Opener", 60, "Shatter", 40, scan=("Mod Env", 30)), F("a", 1600, 6), F("b", 4200, 16, 20), HOLD("a", 700), HOLD("b", 500), CHO, HALL,
      keymode="Touch"),
    P("Attic Piano", W("a", "Tine Melt", 60, "Reed Bend", 10, fine=(-7, 8), scan=("Mod Env", 25)), F("a", 1500, 3, 24, adsr=(1, 1200, 10, 400)), KEYS("a", 3400, 420), A_ONLY, M("a", 1, 700, 0, 300), INS("Tremolo", 45, 50, 30), ROOM,
      drift=60, grain=18),

    # ---- 33-40: basses ----
    P("Brick Dust", W("a", "Shatter", 60, "Sub Swell", 60, semi=(-12, -12), scan=("Filter Env", -40), apart=0), F("a", 700, 22, 34, drive=45, adsr=(1, 280, 8, 120)), HOLD("a", 90), A_ONLY, MONO, DRY, NONE, width=100, grain=40),
    P("Rubber Boot", W("a", "Opener", 5, "Opener", 12, semi=(-12, -24), scan=("Mod Env", 55), apart=0), F("a", 2800, 6, drive=20), HOLD("a", 110), A_ONLY, MONO, M("a", 1, 260, 5, 120), DRY, ROOM, width=100),
    P("Growl Lamp", W("a", "Fold", 30, "Robot Talk", 20, semi=(-12, -12), scan=("LFO", 45), apart=0), LFO("a", 4, "Triangle", "1/8"), F("a", 1300, 26, 16, drive=40), HOLD("a", 120), A_ONLY, LEG, INS("Drive", 40, 50, 40), NONE, width=100),
    P("Deep Pier", W("a", "Tide", 12, "Sub Swell", 5, semi=(-12, -12), scan=("Velocity", 20), apart=0), F("a", 900, 6, 10), HOLD("a", 160), A_ONLY, MONO, DRY, NONE, width=100),
    P("Wire Walk", W("a", "Comb Drift", 50, "Pulsar", 40, semi=(-12, 0), scan=("Mod Env", 40), apart=0), F("a", 1100, 20, 34, adsr=(1, 340, 5, 160)), PLUCK("a", 1200, 180), A_ONLY, MONO, M("a", 1, 400, 0, 160), CHO, ROOM),
    P("Mouth Bass", W("a", "Vowel Walk", 20, "Sub Swell", 30, semi=(-12, -12), scan=("Mod Env", 60), apart=0), F("a", 2600, 8, drive=20), HOLD("a", 130), A_ONLY, LEG, M("a", 90, 500, 20, 200), DRY, ROOM, width=100),
    P("Saw Pit", W("a", "Tide", 70, "Hollow Fill", 85, semi=(-12, -12), fine=(-9, 9), scan=("Filter Env", 15), apart=0), F("a", 480, 28, 42, drive=35, adsr=(1, 360, 18, 160)), HOLD("a", 110), A_ONLY, MONO, DRY, NONE, width=100),
    P("Step Under", W("a", "Sub Swell", 40, "Metal Ladder", 25, semi=(-12, -12), scan=("Noise", 45), apart=0), N("a", 8, 0, "1/16"), F("a", 1500, 20, 20, drive=20), HOLD("a", 120), A_ONLY, MONO, DRY, ECHO, width=100),

    # ---- 41-45: leads ----
    P("Neon Reed", W("a", "Reed Bend", 45, "Opener", 40, scan=("Pressure", 40), scan2=("Mod Env", 20)), F("a", 3200, 10, 10), HOLD("a", 200), A_ONLY, LEG, LFO("a", 5.1, "Sine", delay=700), PM("a", "LFO", 13), M("a", 120, 900, 50, 300), DRY, ECHO,
      wheelvib=40),
    P("Split Beam", W("a", "Pulsar", 25, "Pulsar", 70, semi=(0, 7), scan=("LFO", 35)), LFO("a", 0.5), F("a", 6200, 14, 10), HOLD("a", 240), A_ONLY, LEG, CHO, CROSS),
    P("Glass Whistle", W("a", "Skew", 5, "Prism", 10, semi=(12, 12), scan=("Wheel", 50)), F("a", 7000, 3), A("a", 40, 800, 85, 250, 20), A_ONLY, LEG, LFO("a", 5.6, "Sine", delay=400), PM("a", "LFO", 12), DRY, HALL, wheelscan=0),
    P("Hard Copy", W("a", "Shatter", 30, "Fold", 80, fine=(-8, 8), scan=("Mod Env", -30)), F("a", 4200, 20, 18, drive=50), HOLD("a", 150), A_ONLY, LEG, M("a", 1, 500, 20, 200), INS("Drive", 50, 60, 45), CROSS),
    P("Talking Kite", W("a", "Vowel Walk", 0, "Robot Talk", 40, scan=("Wild Knob", 90), scan2=("LFO", 15)), LFO("a", 0.8), F("a", 5600, 6), HOLD("a", 260), A_ONLY, LEG, CHO, ECHO, wild=30, wheelscan=80),

    # ---- 46-53: arpeggios ----
    P("Rain Counter", W("a", "Bell Bloom", 25, "Glasswork", 30, semi=(0, 12), scan=("Random", 25)), F("a", 6500, 4), PLUCK("a", 900, 900), A_ONLY, ARP("Raindrops", oct=2, scan=60), DRY, SPC("Hall", 65, 55, 34)),
    P("Three Lanes", W("a", "Opener", 10, "Tide", 25, scan=("Mod Env", 45)), F("a", 2400, 24, 30, adsr=(1, 260, 5, 200)), PLUCK("a", 600, 250), M("a", 1, 300, 0, 200), W("b", "Sub Swell", 20, semi=(-12, -12), level=60, scan=("LFO", 15)),
      F("b", 700, 8), PAD("b", 300, 900), ARP("Three Two", scan=35), CROSS, CHO, arpkeys="Layer A"),
    P("Pocket Sequence", W("a", "Pulsar", 30, "Metal Ladder", 20, semi=(0, -12), scan=("Noise", 35)), N("a", 8, 0, "1/16"), F("a", 1800, 26, 26, adsr=(1, 220, 0, 160)), PLUCK("a", 500, 200), A_ONLY, ARP("Broken", oct=2, gate=45, scan=40), DRY, ECHO),
    P("Up The Stairs", W("a", "Octave Stair", 5, "Tine Melt", 20, scan=("LFO", 30)), F("a", 6000, 4), PLUCK("a", 1100, 600), A_ONLY, ARP("Up", oct=3, scan=70), LFO("a", 0.2), CHO, HALL),
    P("Pan Traffic", W("a", "Robot Talk", 30, "Pulsar", 50, scan=("Random", 40)), F("a", 3200, 18, 20, adsr=(1, 240, 0, 180)), PLUCK("a", 600, 260), A_ONLY, ARP("Pan March", oct=2, scan=0), DRY, CROSS, width=140),
    P("Long Exhale", W("a", "Choir Turn", 20, "Aurora", 30, scan=("Mod Env", 40)), F("a", 4200, 6), A("a", 60, 1400, 60, 1600, 30), A_ONLY, M("a", 400, 1500, 20, 900), ARP("Long Short", "1/8", 1, 95, scan=50), ENS, BIG),
    P("Gallop Lights", W("a", "Hollow Fill", 40, "Twin Peaks", 30, fine=(-7, 7), scan=("Filter Env", 30)), F("a", 1300, 24, 38, adsr=(1, 240, 6, 200)), PLUCK("a", 700, 260), A_ONLY, ARP("Gallop", oct=2, scan=25), CHO, CROSS),
    P("Frame Rider", W("a", "Aurora", 40, "Opener", 45, scan=("Off", 0)), F("a", 7000, 6), HOLD("a", 180), A_ONLY, ARP("Scan Up", gate=90, scan=100), INS("Phaser", 35, 50, 30), ECHO),

    # ---- 54-56: odd ones, and a plain start ----
    P("Radio Garden", W("a", "Static Rise", 40, "Robot Talk", 20, scan=("Noise", 70)), W("b", "Prism", 30, semi=(12, -12), level=50, scan=("Noise", 60)), N("a", 6, 20), N("b", 3, 0), PM("a", "Noise", 12), F("a", 3000, 24, type="Band"),
      F("b", 2600, 20, type="High"), HOLD("a", 900), HOLD("b", 900), INS("Ring", 30, 50, 25), CROSS, grain=70),
    P("Reverse Glass", W("a", "Glasswork", 60, "Bell Bloom", 60, semi=(0, 12), scan=("Mod Env", -45)), F("a", 5200, 6), A("a", 1400, 60, 0, 60, 10), A_ONLY, M("a", 1500, 100, 0, 100), DRY, BIG),
    P("Plain Tide", W("a", "Tide", 100, "Tide", 100, fine=(0, 0), bal=-100, level=80, apart=0), F("a", 20000, 0, key=0, src="Off", amt=0), A("a", 1, 100, 100, 60, 0), A_ONLY, DRY, NONE, drift=0, width=100, wheelscan=0, pressbright=0),
]
assert len(PROGRAMS) == 56, len(PROGRAMS)


def main():
    levels_file = root / "tools/bank_levels.json"
    levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
    if "--level" in sys.argv:
        import math
        for line in (root / "build/levels.txt").read_text().splitlines():
            parts = line.split("\t")
            if len(parts) < 4 or parts[0] != "LEVEL":
                continue
            name, rms, peak = parts[1], float(parts[2]), float(parts[3])
            now = levels.get(name, panel.params[0][2])
            step = min(TARGET_DB - rms, 20 * math.log10(PEAK_MAX / max(peak, 1e-6)))
            levels[name] = round(max(-30.0, min(3.0, now + step)), 1)
        levels_file.write_text(json.dumps(levels, indent=1) + "\n")
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names)
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "gz_params.h"', "namespace gz {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[140]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = dict(v)
        if name in levels:
            v["volume"] = levels[name]
        for k, x in v.items():
            _, _, _, lo, hi, _, _, _, _ = panel.params[panel.ID[k]]
            assert lo <= x <= hi, (name, k, x)
        assert len(v) <= 140 and len(name) <= 24, name
        items = ", ".join("{k%s, %gf}" % (k, x) if isinstance(x, float) and x != int(x) else "{k%s, %d}" % (k, x)
                          for k, x in v.items())
        out.append('    {"%s", %d, {%s}},' % (name, len(v), items))
    out += ["};", "}"]
    (root / "src/gz_bank.h").write_text("\n".join(out) + "\n")
    print("bank: %d programs%s" % (len(PROGRAMS), "" if levels else " (not levelled yet)"))


if __name__ == "__main__":
    main()
