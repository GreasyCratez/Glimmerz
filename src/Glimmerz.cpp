// GreasyCratez Glimmerz: a scanning-wave synthesizer in the manner of the late-1990s knob synths.
//
// Signal flow:
//   MIDI -> (arpeggiator, src/gz_arp.h: 32 patterns that can also move the frames) -> up to eight voices (src/gz_engine.h).
//   A voice plays two layers. A layer is two oscillators that each read a wave of sixteen frames (src/gz_waves.h) at a
//   place which envelopes, LFO, noise, wheel, pressure and the Scan macro can move -> balance and stereo spread -> the
//   layer's resonant filter -> its loudness envelope -> pan. The two layers are blended.
//   -> all voices summed -> insert effect -> space (reverb or echo) -> low / mid / high -> width -> volume (src/gz_fx.h) -> out.
//
// Parameters (the list, order and ids live in tools/panel.py, which writes src/gz_params.h; never reorder them):
//   0 Volume (the MPC nudges parameter 0 on every load, so it is the harmless one), then the live macros, both layers, ARP,
//   FX and PLAY. The last 5 are display parameters: where the newest note reads its frames, and the arpeggiator's step. They
//   are reported at most 40 times a second in all, only when a picture would change, never in the two seconds after a load.
//   Nothing in the sound reads them.
// Sound is made 32 samples at a time whatever the block size, so it is the same at every buffer setting.
#include "gz_engine.h"
#include "gz_arp.h"
#include "gz_fx.h"
#include "gz_bank.h"
#include "gc_preset_report.h"

using namespace gz;

class Glimmerz : public mpc::Plugin {
    Ctl ctl;
    gzfx::Effects fx;
    gzfx::OutSet outSet;
    Voice voice[MAXV];
    bool byArp[MAXV] = {false};                        // this voice was started by the arpeggiator
    Controls ctrl[16]{};
    Arp arp;
    std::atomic<bool> clear{true};
    float sr = 44100, lastPitch = -1, bpm = 120;
    double songBeats = 0, clockBeats[2 * NLAY] = {0};  // each layer: LFO, noise (beats per turn, 0 = free)
    bool song = false;
    unsigned sequence = 0;
    int stack[16]{}, stackCh[16]{}, stackVel[16]{}, stackN = 0;      // held notes, for Mono and Legato
    bool keyDown[128] = {false};
    float bufL[TICK]{}, bufR[TICK]{};
    int bufPos = TICK, silent = 0;
    // arpeggiator settings, once a block
    struct ArpSet { bool on = false, hold = false; int pattern = 0, range = 1, plays = 0, add = 0; double beats = 0.25; float gate = 0.5f, swing = 0, accent = 0, chance = 1; } as;
    int arpStep = -1;
    static constexpr int kShow = 5, kGrid = 30;        // live display: two pictures a frame; the arp's lamp has 16
    int shown[kShow], liveClock = 0, liveQuiet = 0, liveNext = 0;

    static mpc::PluginInfo infoForHost() {
        mpc::PluginInfo i;
        i.name = "Glimmerz";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('G', 'l', 'r', 'z');
        i.version = 1000;                               // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 441000;
        return i;
    }
    void bank() {
        Patch seedPatch{};
        for (int j = 0; j < Count; j++) {
            auto d = descriptor(j);
            if (j >= kSound) d.automatable = false;
            addParam(d);
            seedPatch[j] = d.def;
        }
        for (const auto& program : factoryBank) {
            Patch p = seedPatch;
            for (int j = 0; j < program.count; j++) p[program.values[j].id] = program.values[j].value;
            addProgram(program.name, std::vector<float>(p.begin(), p.end()));
        }
    }
    static int pick(float x, int n) { return std::min(n - 1, std::max(0, int(x + 0.5f))); }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }
    static Slots slots(const Patch& p, int at) {
        Slots m;
        m.s1 = pick(p[at], NSRC); m.a1 = p[at + 1] * 0.01f;
        m.s2 = pick(p[at + 2], NSRC); m.a2 = p[at + 3] * 0.01f;
        return m;
    }
    Env adsr(const Patch& p, int at) const {
        Env e;
        e.atk = envCoef(p[at], sr); e.dec = envCoef(p[at + 1], sr); e.sus = p[at + 2] * 0.01f; e.rel = envCoef(p[at + 3], sr);
        return e;
    }

    // ---- parameters -> engine settings, once a block ------------------------------------------------------
    void derive(const Patch& p, const mpc::ProcessContext& ctx) {
        Ctl& c = ctl;
        c.sr = sr;
        bpm = float(ctx.transport.bpm);
        if (!ctx.transport.tempoValid || !(bpm >= 20 && bpm <= 400)) bpm = 120;
        song = ctx.transport.playing && ctx.transport.ppqValid;
        if (song) songBeats = ctx.transport.ppqPos - double(TICK - bufPos) * bpm / (60.0 * sr);
        const float ticks = sr / TICK;
        static const float beats[] = {0, 16, 8, 4, 2, 1, 2.0f / 3, 0.5f, 1.0f / 3, 0.25f};
        const float mixAB = (p[kblend] * 0.01f + 1) * 0.125f;                               // a quarter turn from A to B
        for (int n = 0; n < NLAY; n++) {
            const int q = n * (kb1wave - ka1wave);
            LayerSet& s = c.lay[n];
            for (int o = 0; o < 2; o++) {
                const int w = q + o * (ka2wave - ka1wave);
                s.wave[o] = pick(p[ka1wave + w], NWAVES);
                s.frame[o] = p[ka1frame + w] * 0.01f;
                s.tune[o] = float(whole(p[ka1semi + w])) + p[ka1fine + w] * 0.01f;
            }
            const float bal = (p[kabal + q] * 0.01f + 1) * 0.125f;
            s.gain[0] = std::max(0.0f, fastSin(bal + 0.25f)); s.gain[1] = std::max(0.0f, fastSin(bal));
            s.scan = slots(p, kaws1 + q); s.pitch = slots(p, kaps1 + q);
            s.pitch.a1 *= std::fabs(s.pitch.a1); s.pitch.a2 *= std::fabs(s.pitch.a2);      // fine near zero, two octaves at the end
            const float lev = p[kalevel + q] * 0.01f;
            s.level = lev * lev * clampf(1.41421356f * fastSin(n ? mixAB : mixAB + 0.25f), 0.0f, 1.0f);
            s.pan = p[kapan + q] * 0.01f; s.apart = p[kaapart + q] * 0.01f; s.vel = p[kavel + q] * 0.01f;
            s.ftype = pick(p[kaftype + q], 4); s.cut = p[kacut + q];
            const float r = p[kares + q] * 0.01f, d = p[kafdrv + q] * 0.01f;
            s.kres = 3.85f * r * std::sqrt(r);
            s.drvIn = 0.6f * (1 + 7 * d * d); s.drvOut = (1.0f / 0.6f) / (1 + 1.6f * d);
            s.fkey = p[kafkey + q] * 0.01f; s.fenv = p[kafenv + q] * 0.01f;
            s.fs = pick(p[kafs + q], NSRC); s.fa = p[kafa + q] * 0.01f;
            s.fe = adsr(p, kafatk + q); s.ae = adsr(p, kaaatk + q); s.me = adsr(p, kamatk + q);
            s.lshape = pick(p[kalshape + q], 7); s.ldelay = p[kaldelay + q] * 0.001f * ticks;
            s.nsmooth = p[kansmooth + q] * 0.01f;
            for (int k = 0; k < 2; k++) {
                Clock& l = k ? s.noise : s.lfo;
                const int sy = pick(p[(k ? kansync : kalsync) + q], 10);
                l.inc = std::min(1.0f, (sy > 0 ? bpm / (60.0f * beats[sy]) : p[(k ? kanrate : kalrate) + q]) / ticks);
                l.locked = sy > 0 && song;
                clockBeats[2 * n + k] = beats[sy];
            }
        }
        c.scan = p[kscan] * 0.01f; c.bright = p[kbright] * 0.01f; c.shimmer = p[kshimmer] * 0.01f; c.wild = p[kwild] * 0.01f;
        c.keymode = pick(p[kkeymode], 5); c.split = whole(p[ksplit]);
        as.on = p[karpon] >= 0.5f; as.hold = p[karphold] >= 0.5f; as.pattern = pick(p[karppat], kPatterns);
        static const double steps[] = {2, 1, 2.0 / 3, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
        as.beats = steps[pick(p[karprate], 8)]; as.range = pick(p[karpoct], 5); as.plays = pick(p[karpkeys], 3); as.add = whole(p[karpadd]);
        as.gate = p[karpgate] * 0.01f; as.swing = p[karpswing] * 0.005f; as.accent = p[karpaccent] * 0.01f; as.chance = p[karpchance] * 0.01f;
        c.arpScan = p[karpscan] * 0.01f;
        static const int limits[] = {1, 1, 4, 6, 8};
        const int mode = pick(p[kvoices], 5);
        c.mono = mode < 2; c.legato = mode == 1;
        c.limit = c.mono && as.on && as.plays ? 2 : limits[mode];                           // one voice for the hand, one for the arp
        c.glide = p[kglide]; c.bendRange = float(whole(p[kbend])); c.octave = float(whole(p[koctave]));
        c.wheelScan = p[kwheelscan] * 0.01f; c.wheelVib = p[kwheelvib] * 0.01f;
        c.pressScan = p[kpresscan] * 0.01f; c.pressBright = p[kpressbright] * 0.01f;
        c.drift = p[kdrift] * 0.01f; c.phaseReset = p[kphase] >= 0.5f; c.smooth = p[ksmooth] >= 0.5f; c.grain = p[kgrain] * 0.01f;

        gzfx::OutSet& o = outSet;
        o.fx[0].type = pick(p[kftype1], 16); o.fx[0].time = p[kftime1] * 0.01f; o.fx[0].tone = p[kftone1] * 0.01f; o.fx[0].depth = p[kfdep1] * 0.01f;
        o.fx[0].mix = clampf((p[kfmix1] + p[kwash]) * 0.01f, 0.0f, 1.0f);
        o.fx[1].type = pick(p[kftype2], 7); o.fx[1].time = p[kftime2] * 0.01f; o.fx[1].tone = p[kftone2] * 0.01f; o.fx[1].depth = p[kfdep2] * 0.01f;
        o.fx[1].mix = p[kfmix2] * 0.01f;
        o.parallel = p[kfxroute] >= 0.5f;
        auto gain = [](float dB) { return std::pow(10.0f, dB * 0.05f); };
        o.low = gain(p[klow]); o.mid = gain(p[kmid]); o.high = gain(p[khigh]); o.volume = gain(p[kvolume]);
        o.width = p[kwidth] * 0.01f; o.bpm = bpm;
    }

    // ---- notes ---------------------------------------------------------------------------------------------
    // Starts a note and says which voice took it. mask: the layers it may use (1 A, 2 B).
    int play(int ch, int n, float vel, int mask, bool fromArp, float scan = 0, float pan = 0) {
        const Ctl& c = ctl;
        float from = c.glide > 0 ? lastPitch : -1.0f;
        lastPitch = float(n);
        int k = -1;
        bool tie = false;
        if (c.mono) {
            k = fromArp && c.limit > 1 ? 1 : 0;
            Voice& v = voice[k];
            tie = c.legato && v.active() && v.down && v.mask == mask;
            if (v.active() && c.glide > 0) from = v.pitch;
        } else {
            for (int i = 0; i < c.limit && k < 0; i++)
                if (voice[i].active() && voice[i].note == n && voice[i].ch == ch && byArp[i] == fromArp) k = i;     // played again: same voice
            for (int i = 0; i < c.limit && k < 0; i++)
                if (!voice[i].sounding()) k = i;
            if (k < 0) {
                k = 0;
                for (int i = 1; i < c.limit; i++) {
                    const Voice &v = voice[i], &b = voice[k];
                    if (v.releasing != b.releasing ? v.releasing : v.releasing ? v.loud() < b.loud() : v.stamp < b.stamp) k = i;
                }
            }
        }
        byArp[k] = fromArp;
        voice[k].start(c, n, ch, vel, ++sequence, from, tie, mask, scan, pan);
        return k;
    }
    int handMask() const { return !as.on ? 3 : as.plays == 1 ? 2 : as.plays == 2 ? 1 : 0; }      // what the keys play themselves
    void noteOn(int ch, int n, int velocity) {
        keyDown[n & 127] = true;
        if (as.on) arp.press(n, velocity, ch, as.hold || ctrl[ch].pedal);
        const int mask = handMask();
        if (!mask) return;
        if (ctl.mono && stackN < 16) { stack[stackN] = n; stackVel[stackN] = velocity; stackCh[stackN++] = ch; }
        play(ch, n, velocity / 127.0f, mask, false);
    }
    void noteOff(int ch, int n) {
        keyDown[n & 127] = false;
        arp.release(n, as.hold || ctrl[ch].pedal);
        if (ctl.mono) {
            for (int i = 0; i < stackN; i++)
                if (stack[i] == n && stackCh[i] == ch) {
                    for (int j = i; j + 1 < stackN; j++) { stack[j] = stack[j + 1]; stackCh[j] = stackCh[j + 1]; stackVel[j] = stackVel[j + 1]; }
                    stackN--;
                    break;
                }
            Voice& v = voice[0];
            if (byArp[0] || !v.active() || v.note != n) return;
            if (stackN > 0) {                                  // fall back to the key still held
                v.start(ctl, stack[stackN - 1], stackCh[stackN - 1], v.vel, ++sequence, ctl.glide > 0 ? v.pitch : -1.0f, true, v.mask);
                return;
            }
            v.off(ctrl[ch].pedal);
            return;
        }
        for (int i = 0; i < MAXV; i++) {
            Voice& v = voice[i];
            if (!byArp[i] && v.active() && v.ch == ch && v.note == n && v.down) v.off(ctrl[ch].pedal);
        }
    }
    void midi(const mpc::MidiEvent& e) {
        const int ch = e.channel();
        Controls& k = ctrl[ch];
        if (e.isNoteOn()) { noteOn(ch, e.note(), e.velocity()); return; }
        if (e.isNoteOff()) { noteOff(ch, e.note()); return; }
        if (e.isPitchBend()) k.bend = e.pitchBend() / 8192.0f;
        if (e.isAftertouch()) k.pressure = e.data[1] / 127.0f;
        if (!e.isController()) return;
        const int cc = e.controller();
        const float x = e.controllerValue() / 127.0f;
        if (cc == 1) k.wheel = x;
        if (cc == 64) {
            k.pedal = x >= 0.5f;
            if (!k.pedal)
                for (auto& v : voice)
                    if (v.active() && v.ch == ch && v.held) v.off(false);
        }
        if (cc == 121) k = Controls{};
        if (cc == 123 || cc == 120) {
            stackN = 0;
            arp.clear();
            std::fill(keyDown, keyDown + 128, false);
            for (auto& v : voice)
                if (v.sounding() && v.ch == ch) { if (cc == 120) v.kill(); else v.off(false); }
        }
    }

    // ---- the arpeggiator: once every 32 samples --------------------------------------------------------------
    void let(Arp::Out& o) {
        if (o.on && voice[o.voice].stamp == o.stamp && voice[o.voice].down) voice[o.voice].off(false);
        o.on = false;
    }
    void arpNote(int note, int from, float push, float length, float scan, float pan) {
        while (note > 127) note -= 12;
        const float vel = clampf(arp.vel[from] * (1.0f / 127.0f) * lerp(1.0f, push, as.accent), 0.02f, 1.0f);
        for (int twice = 0; twice < (as.add > 0 ? 2 : 1); twice++) {
            const int n = note + twice * as.add;
            if (n > 127) break;
            const int k = play(arp.ch[from], n, vel, as.plays == 1 ? 1 : as.plays == 2 ? 2 : 3, true, scan, pan);
            Arp::Out* slot = &arp.out[0];
            for (auto& o : arp.out) { if (!o.on) { slot = &o; break; } if (o.left < slot->left) slot = &o; }
            if (slot->on) let(*slot);
            *slot = {true, k, voice[k].stamp, length};
        }
    }
    void fire(long long step, float stepSamples) {
        int s[Arp::kKeys];
        const int n = arp.sorted(s), total = n * std::max(1, as.range);
        const long long at = song ? step : arp.count;
        const int col = int(((at % 16) + 16) % 16), c = arp.count++;
        arpStep = col;
        if (as.chance < 0.999f && arp.rnd() > as.chance) return;
        auto low = [&](int i) { int j = 0; for (int q = 0; q < n; q++) if (arp.key[q] == s[i]) j = q; return j; };       // where that key's velocity is
        auto note = [&](int i, float push, float length, float scan, float pan) { arpNote(s[i % n] + 12 * (i / n), low(i % n), push, length, scan, pan); };
        const float len = stepSamples * as.gate;
        if (as.pattern < kRules) {
            const float push = c % 4 == 0 ? 1.12f : 0.62f;
            auto up = [&](int i) { return total > 1 ? float(i) / float(total - 1) : 0.0f; };
            int i = c % total;
            switch (as.pattern) {
            case 1: i = total - 1 - i; break;
            case 2: if (total > 1) { i = c % (2 * total - 2); if (i >= total) i = 2 * total - 2 - i; } break;
            case 3: arpNote(arp.key[i % n] + 12 * (i / n), i % n, push, len, up(i), 0); return;
            case 4: i = std::min(total - 1, int(arp.rnd() * total)); break;
            case 5: { const int o = c % std::max(1, as.range); for (int k = 0; k < n; k++) note(k + n * o, push, len, up(n * o), 0); return; }
            case 6: i = total > 1 && (c & 1) ? 1 + (c / 2) % (total - 1) : 0; break;
            case 7: i = i % 2 ? total - 1 - i / 2 : i / 2; break;
            default: break;
            }
            note(i, push, len, up(i), 0);
            return;
        }
        const Pattern& r = kRows[as.pattern - kRules];
        const char what = r.note[col];
        if (what == '.' || what == '-') return;
        int ties = 0;
        while (col + ties + 1 < 16 && r.note[col + ties + 1] == '-') ties++;
        auto part = [](char d) { const int v = d - '0'; return v < 0 || v > 9 ? 0.0f : v >= 5 ? (v - 5) * 0.25f : (v - 5) * 0.2f; };
        const float push = r.push[col] >= '1' && r.push[col] <= '9' ? 0.2f + (r.push[col] - '0') * 0.105f : 0.7f;
        const float length = stepSamples * (float(ties) + as.gate), scan = part(r.scan[col]), pan = part(r.pan[col]) * 0.9f;
        const long long cycle = at >= 0 ? at / 16 : 0;
        const int oct = n * int(cycle % std::max(1, as.range));
        if (what == 'c') { for (int k = 0; k < n; k++) note(k + oct, push, length, scan, pan); return; }
        if (what == 'r') { note(std::min(total - 1, int(arp.rnd() * total)), push, length, scan, pan); return; }
        note(what - '0' + oct, push, length, scan, pan);
    }
    void runArp() {
        if (!as.on) {
            if (arpStep >= 0 || arp.n > 0) { for (auto& o : arp.out) let(o); arp.clear(); arpStep = -1; }
            return;
        }
        bool pedal = false;
        for (const auto& k : ctrl) pedal = pedal || k.pedal;
        if (!as.hold && !pedal)
            for (int i = arp.n - 1; i >= 0; i--) if (!keyDown[arp.key[i] & 127]) arp.drop(arp.key[i]);
        const float stepSamples = float(as.beats * 60.0 / bpm * sr);
        if (arp.n > 0) {
            const double pos = song ? songBeats / as.beats : arp.pos;
            long long now = (long long)std::floor(pos);
            const double part = pos - double(now);
            if ((now & 1) && part < as.swing) now--;                          // the off-beat step waits for the swing
            if (arp.lastStep == -1 && song && part > 0.5) arp.lastStep = now; // played well before the next step: wait for it
            else if (arp.lastStep == -1 || now != arp.lastStep) {
                arp.lastStep = now == -1 ? -2 : now;
                fire(now, stepSamples);
            }
            arp.pos += double(TICK) / stepSamples;
        } else { arpStep = -1; arp.lastStep = -1; arp.pos = 0; }
        for (auto& o : arp.out) if (o.on && (o.left -= TICK) <= 0) let(o);
    }

    // ---- 32 samples of sound -----------------------------------------------------------------------------------
    void tick() {
        const double beatsPerTick = TICK * bpm / (60.0 * sr);
        for (int n = 0; n < NLAY; n++) {
            if (ctl.lay[n].lfo.locked) ctl.lay[n].lfo.song = songBeats / clockBeats[2 * n];
            if (ctl.lay[n].noise.locked) ctl.lay[n].noise.song = songBeats / clockBeats[2 * n + 1];
        }
        runArp();
        if (song) songBeats += beatsPerTick;
        for (int i = 0; i < TICK; i++) bufL[i] = bufR[i] = 0;
        bool busy = false;
        for (int i = 0; i < MAXV; i++) {
            Voice& v = voice[i];
            if (!v.sounding()) continue;
            if (i >= ctl.limit && v.active() && !v.releasing) v.off(false);   // voices beyond a lowered limit let go
            v.render(ctl, ctrl[v.ch], bufL, bufR);
            busy = true;
        }
        if (busy) silent = 0;
        if (silent > int(10 * sr)) return;                                    // nothing left in the effects: rest
        fx.process(bufL, bufR, outSet);
        float peak = 0;
        for (int i = 0; i < TICK; i++) peak = std::max(peak, std::fabs(bufL[i]) + std::fabs(bufR[i]));
        silent = peak > 1e-6f ? 0 : silent + TICK;
    }

    // ---- the live pictures: audio thread, once a block, bounded ---------------------------------------------
    void show(int frames) {
        if (liveQuiet > 0) { liveQuiet -= frames; return; }
        if ((liveClock -= frames) > 0) return;
        liveClock = int(sr / 20);
        const Voice* newest = nullptr;
        for (const auto& v : voice)
            if (v.active() && (!newest || v.stamp > newest->stamp)) newest = &v;
        int want[kShow], sent = 0;
        for (int k = 0; k < 4; k++) {
            const LayerSet& s = ctl.lay[k / 2];
            const bool on = newest && newest->lay[k / 2].on;
            const float at = on ? newest->lay[k / 2].osc[k & 1].at / float(NF - 1) : s.frame[k & 1] + ctl.scan;      // at rest: where a note would start
            want[k] = int(clampf(at, 0.0f, 1.0f) * kGrid + 0.5f);
        }
        want[4] = arpStep + 1;
        for (int n = 0; n < kShow && sent < 2; n++) {       // the step first, then each frame in its turn
            const int j = n == 0 ? 4 : (liveNext + n - 1) % 4;
            if (want[j] == shown[j]) continue;
            shown[j] = want[j];
            set(klivea1 + j, want[j] * (1.0f / (j == 4 ? 16 : kGrid)));
            notifyHostParameterChanged(klivea1 + j);
            sent++;
            if (n) liveNext = (j + 1) % 4;
        }
    }

  public:
    Glimmerz() : mpc::Plugin(infoForHost()) {
        rom();                                         // build the waves now, not in process()
        for (auto& v : voice) v.kill();
        bank();
        std::fill(shown, shown + kShow, -1);
    }
    bool formatValue(int index, float value, std::string& out) override {
        if (index >= kSound) { out.clear(); return true; }               // pictures: no text
        char b[24];
        const auto& d = param(index);
        const int v = whole(value);
        if (index == ksplit) {
            static const char* const name[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            const int k = std::min(127, std::max(0, v));
            std::snprintf(b, sizeof b, "%s%d", name[k % 12], k / 12 - 2);
            out = b; return true;
        }
        if (index == kapan || index == kbpan) {
            if (v == 0) out = "Centre"; else { std::snprintf(b, sizeof b, "%s %d", v < 0 ? "L" : "R", std::abs(v)); out = b; }
            return true;
        }
        if (index == kblend || index == kabal || index == kbbal) {
            const char *one = index == kblend ? "A" : "1", *two = index == kblend ? "B" : "2";
            if (v == 0) out = "Even"; else { std::snprintf(b, sizeof b, "%s +%d", v < 0 ? one : two, std::abs(v)); out = b; }
            return true;
        }
        if (index == kftime1 || index == kftime2) {
            using namespace gzfx;
            const int type = int(get(index == kftime1 ? kftype1 : kftype2) + 0.5f);
            const float x = fxTime(type, 0.01f * value);
            if (type == fxOff) { out = "-"; return true; }
            if (type == fxEcho || type == fxCross) { out = kDivision[divisionOf(0.01f * value)]; return true; }
            if (type <= fxPlate) std::snprintf(b, sizeof b, x < 9.95f ? "%.1f s" : "%.0f s", double(x));
            else if (type == fxGated) std::snprintf(b, sizeof b, "%.0f ms", double(1000 * x));
            else std::snprintf(b, sizeof b, x < 9.995f ? "%.2f Hz" : x < 999.5f ? "%.0f Hz" : "%.1f kHz", double(x < 999.5f ? x : x * 0.001f));
            out = b; return true;
        }
        if (!std::strcmp(kUnit[index], "ms")) {
            if (value < 0.5f) out = "0 ms";
            else {
                if (value < 999.5f) std::snprintf(b, sizeof b, "%.0f ms", double(value));
                else std::snprintf(b, sizeof b, value < 9950 ? "%.1f s" : "%.0f s", double(value * 0.001f));
                out = b;
            }
            return true;
        }
        if (!std::strcmp(kUnit[index], "Hz") && value >= 999.5f) { std::snprintf(b, sizeof b, value < 9950 ? "%.2f kHz" : "%.1f kHz", double(value * 0.001f)); out = b; return true; }
        if (d.min < 0 && std::strcmp(kUnit[index], "dB") && std::strcmp(kUnit[index], "ct")) {
            if (v == 0) out = "0"; else { std::snprintf(b, sizeof b, *kUnit[index] == '%' ? "%+d %%" : !std::strcmp(kUnit[index], "st") ? "%+d st" : "%+d", v); out = b; }
            return true;
        }
        if (*kUnit[index]) { out = d.display(value) + " " + kUnit[index]; return true; }
        return false;
    }
    void prepare(double, int) override { reset(); }
    void reset() override { clear.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1) return;
        Patch p;
        for (int j = 0; j < Count; j++) {
            float x = get(j);
            p[j] = std::isfinite(x) ? x : param(j).def;
        }
        const float rate = ctx.sampleRate >= 16000 && ctx.sampleRate <= 192000 ? float(ctx.sampleRate) : 44100;
        if (clear.exchange(false, std::memory_order_acq_rel) || sr != rate) {
            sr = rate;
            fx.clear(sr);
            for (auto& v : voice) v.kill();
            for (auto& k : ctrl) k = Controls{};
            arp.clear(); arpStep = -1;
            std::fill(keyDown, keyDown + 128, false);
            stackN = 0; sequence = 0; lastPitch = -1; songBeats = 0; bufPos = TICK; silent = 1 << 28;
            std::fill(shown, shown + kShow, -1);
            liveQuiet = int(2 * sr);
        }
        derive(p, ctx);
        int event = 0, done = 0;
        while (done < ctx.numFrames) {
            if (bufPos >= TICK) {
                while (event < ctx.numMidiEvents && ctx.midi[event].sampleOffset <= done) midi(ctx.midi[event++]);
                tick();
                bufPos = 0;
            }
            const int n = std::min(TICK - bufPos, ctx.numFrames - done);
            for (int i = 0; i < n; i++) {
                ctx.outputs[0][done + i] = bufL[bufPos + i];
                if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = bufR[bufPos + i];
            }
            bufPos += n; done += n;
        }
        while (event < ctx.numMidiEvents) midi(ctx.midi[event++]);
        show(ctx.numFrames);
    }
};
GC_PLUGIN_ENTRY(Glimmerz)
