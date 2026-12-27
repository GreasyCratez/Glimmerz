#!/usr/bin/env python3
"""Turns every Q-Linked parameter of the real library while keys are played (the shared qlink_check plays no notes).
Run after tools/build_all.py:  python tools/qlink_notes.py [parameter name or index ...]"""
import json, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE.parents[1] / "tools"))
import build as sdk_build

exe = HERE / "build" / "qlink_notes.exe"
subprocess.run(sdk_build.find_zig(None) + ["c++", "-O2", "-std=c++17", "-I", str(HERE.parents[1] / "framework"),
               str(HERE / "tools" / "qlink_notes.cpp"), "-o", str(exe)], check=True)
params = json.loads((HERE / "build" / "params.json").read_text(encoding="utf8"))["params"]
by = {p["name"]: p for p in params}
used = {v for page in json.loads((HERE / "skins" / "Q-Links.json").read_text(encoding="utf8"))["Screen Mode Q-Links"]["map"]
        for v in page["Q-Links"].values() if v >= 0}

ALLOW = {"Wash": "stops where the insert is fully dry or fully wet", "Split Key": "heard only inside the played range",
         "Arp Chance": "a chance: two seconds hold few steps"}          # moves the sound, but not at every step


def value(name, v):
    """'12=0.5' for a parameter: a number from 0 to 1, or the text of a choice."""
    p = by[name]
    return "%d=%.5f" % (p["index"], p["choices"].index(v) / (len(p["choices"]) - 1) if isinstance(v, str) else v)


def around(name):
    """What has to be set before this parameter can be heard."""
    m = re.match(r"([AB]) (.+)$", name)
    if m:
        L, what = m[1] + " ", m[2]
        n = re.match(r"(Scan|Filter|Pitch) (Source|Amount)( [12])?$", what)
        if n:
            other = L + n[1] + (" Amount" if n[2] == "Source" else " Source") + (n[3] or "")
            return {"Wild": 0.6, other: 1.0 if n[2] == "Source" else "LFO"}
        for q, src in (("LFO ", "LFO"), ("Noise ", "Noise"), ("Mod ", "Mod Env")):
            if what.startswith(q):
                return {L + "Pitch Source 1": src, L + "Pitch Amount 1": 1.0, L + "Amp Release": 0.7}
        if re.match(r"Filter (Attack|Decay|Sustain|Release)", what):
            return {L + "Filter Env": 1.0, L + "Cutoff": 0.3, L + "Amp Release": 0.7}
    if name.startswith("Arp"):
        return {} if name == "Arp" else {"Arp": "On"} if name != "Arp Scan" else {"Arp": "On", "Arp Pattern": 0.8}
    if name == "Wild":
        return {"A Filter Source": "Wild Knob", "A Filter Amount": 1.0}
    if name == "Split Key":
        return {"Key Mode": "Split"}
    for q in ("Insert ", "Space "):
        if name.startswith(q) and not name.endswith("Mix"):
            return {q + "Mix": 0.7}
    if name == "FX Route":
        return {"Insert Mix": 0.7, "Space Mix": 0.7}
    return {}


def job(p):
    r = subprocess.run([str(exe), str(HERE / "build" / "native" / "glimmerz.dll"), str(p["index"])] +
                       [value(k, v) for k, v in around(p["name"]).items()], capture_output=True, text=True)
    return r.returncode, r.stdout.strip() or "LOOK  %s: no answer (exit %d)" % (p["name"], r.returncode)


todo = [p for p in params if p["index"] in used and (len(sys.argv) < 2 or p["name"] in sys.argv[1:] or str(p["index"]) in sys.argv[1:])]
look = 0
with ThreadPoolExecutor(6) as pool:
    for code, text in pool.map(job, todo):
        why = ALLOW.get(next((k for k in ALLOW if " %s " % k in text), "")) if "NOWHERE" not in text else None
        print(text + (" (allowed: %s)" % why if code and why else ""), flush=True)
        look += code != 0 and not why
print("qlink_notes: %d of %d to look at" % (look, len(todo)))
sys.exit(1 if look else 0)
