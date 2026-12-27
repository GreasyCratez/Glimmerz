// Glimmerz engine: the voices. No allocation, locks, files or logging anywhere in here. Original code (MIT).
//
// How a voice works.
//   A note plays two layers, A and B (both, or one of them: Key Mode). A layer is two scanning oscillators: each reads a
//   wave of sixteen frames at a place that glides, so moving the place morphs the sound. SCAN MOD, the Scan macro, the
//   wheel, pressure and the arpeggiator all push that place. The two are balanced, set apart left and right, sent
//   through the layer's own resonant filter (one a side when they are apart) and its loudness envelope.
//   Every layer has three envelopes (Mod, Filter, Amp), one LFO and one noise generator. They and six more sources can
//   be patched to the scan place, the pitch (two each) and the filter. Worked out every 32 samples, glided in between.
//   The voice's four filters (A left, A right, B left, B right) run side by side in one vector of four, which costs no
//   more than one of them alone. Vectors only ever live on the stack: the host's allocator may not align them on 32-bit ARM.
#pragma once
#include "gz_core.h"
#include "gz_params.h"
#include "gz_waves.h"
#include <array>
#include <cstring>

namespace gz {
constexpr int MAXV = 8, NLAY = 2, NSRC = 12;
typedef std::array<float, Count> Patch;
inline float envCoef(float ms, float sr) { return 1.0f - std::exp(-float(TICK) / (sr * 0.001f * ms * 0.35f)); }

struct Env { float atk = 1, dec = 1, sus = 1, rel = 1; };
struct Slots { int s1 = 0, s2 = 0; float a1 = 0, a2 = 0; float sum(const float* s) const { return s[s1] * a1 + s[s2] * a2; } };
struct Clock { float inc = 0; bool locked = false; double song = 0; };
struct LayerSet {
    int wave[2] = {0, 0};
    float frame[2] = {0, 0}, tune[2] = {0, 0}, gain[2] = {1, 1};
    Slots scan, pitch;
    float level = 0, pan = 0, apart = 0, vel = 0;
    int ftype = 0, fs = 0, lshape = 0;
    float cut = 5000, kres = 0, fkey = 0, fenv = 0, fa = 0, drvIn = 0.6f, drvOut = 1.67f, ldelay = 0, nsmooth = 0;
    Env fe, ae, me;
    Clock lfo, noise;
};
struct Ctl {
    float sr = 44100;
    LayerSet lay[NLAY];
    float scan = 0, bright = 0, shimmer = 0, wild = 0, arpScan = 0;
    int keymode = 0, split = 60, limit = 8;
    bool mono = false, legato = false, phaseReset = false, smooth = true;
    float grain = 0, drift = 0, octave = 0, glide = 0, bendRange = 2, wheelScan = 0, wheelVib = 0, pressScan = 0, pressBright = 0;
};
struct Controls { float bend = 0, wheel = 0, pressure = 0; bool pedal = false; };

struct OscState {
    uint32_t ph = 0, inc = 0;
    int level = -1, bits = 12, span = 0;
    const int16_t* t = nullptr;
    float at = 0, dat = 0, driftNow = 0, driftTo = 0;      // at: the place in the row, 0..15
};
typedef float V4 __attribute__((vector_size(16)));
struct Lanes { float v[4] = {0, 0, 0, 0}; V4 get() const { V4 x; std::memcpy(&x, v, 16); return x; } void put(V4 x) { std::memcpy(v, &x, 16); } };
struct Ramp { Lanes now, step; void to(const float* t, bool snap) { for (int i = 0; i < 4; i++) { if (snap) now.v[i] = t[i]; step.v[i] = (t[i] - now.v[i]) * (1.0f / TICK); } } void hold() { step = Lanes{}; } };
struct EnvState { float v = 0; int st = 0; };
struct Layer {
    OscState osc[2];
    EnvState fe, ae, me;
    float kNow = 0, amp = 0, gate = 1, src[NSRC] = {0};
    float lph = 0, lrnd = 0, lval = 0, nph = 0, na = 0, nb = 0;
    bool on = false;
    bool sounding() const { return ae.st != 0 || amp > 1e-5f; }
};

struct Voice {
    int note = -1, ch = 0, mask = 3;
    float vel = 0, pitch = 60, target = 60, glideCoef = 1, flip = 1, random = 0, scanPush = 0, panPush = 0;
    bool down = false, releasing = false, held = false, fresh = true;
    unsigned stamp = 0;
    Layer lay[NLAY];
    Lanes z[4], res;                                   // the filters: four stages, resonance
    Ramp G, D, in0, in1, out;                          // cutoff, the loop's divider, each oscillator's way in, the way out
    int age = 0, fade = 0;
    uint32_t rng = 1;
    struct Next { int note, ch, mask; float vel, from, scan, pan; unsigned seq; bool off; } next{};

    bool active() const { return fade > 0 || lay[0].ae.st != 0 || lay[1].ae.st != 0; }
    bool sounding() const { return active() || lay[0].amp > 1e-5f || lay[1].amp > 1e-5f; }
    float loud() const { return std::max(lay[0].amp, lay[1].amp); }
    void kill() {
        for (auto& l : lay) l = Layer{};
        note = -1; fade = 0; for (auto& q : z) q = Lanes{}; out = Ramp{}; down = releasing = held = false; fresh = true;
    }
    void off(bool pedal) {
        down = false;
        if (pedal) { held = true; return; }
        held = false; releasing = true;
        if (fade > 0) { next.off = true; return; }
        for (auto& l : lay) for (EnvState* e : {&l.fe, &l.ae, &l.me}) if (e->st) e->st = 3;
    }
    float rnd() { rng = rng * 1664525u + 1013904223u; return float(rng >> 8) * (1.0f / 16777216.0f); }

    void slide(const Ctl& c, int nn, float from) {
        target = float(nn);
        if (from >= 0 && c.glide > 0) {
            pitch = from;
            glideCoef = 1.0f - std::exp(-float(TICK) / (c.sr * 0.001f * c.glide * 0.33f));
        } else { pitch = target; glideCoef = 1; }
    }
    // mask: 1 layer A may play, 2 layer B. scan and pan: the arpeggiator's push for this note.
    void start(const Ctl& c, int nn, int channel, float v, unsigned seq, float from, bool tie, int m, float scan = 0, float pan = 0) {
        bool was = sounding();
        note = nn; ch = channel; stamp = seq; down = true; held = releasing = false;
        if (tie && was) { slide(c, nn, from); return; }
        if (was && loud() > 1e-4f) { next = {nn, channel, m, v, from, scan, pan, seq, false}; fade = 4; return; }    // a 3 ms fade first
        begin(c, {nn, channel, m, v, from, scan, pan, seq, false});
    }
    void begin(const Ctl& c, const Next& q) {
        slide(c, q.note, q.from);
        vel = q.vel; mask = q.mask; scanPush = q.scan; panPush = q.pan;
        flip = (q.seq & 1u) ? 1.0f : -1.0f;
        rng = hash32(q.seq * 2246822519u + uint32_t(q.note)) | 1u;
        random = 2 * rnd() - 1;
        const bool a = c.keymode == 1 ? q.note < c.split : c.keymode != 4, b = c.keymode == 1 ? q.note >= c.split : c.keymode != 3;
        const bool use[2] = {a && (q.mask & 1), b && (q.mask & 2)};
        for (int i = 0; i < NLAY; i++) {
            Layer& l = lay[i];
            l = Layer{};
            for (auto& o : l.osc) if (!c.phaseReset) o.ph = hash32(rng += 0x9e3779b9u);
            l.lph = c.phaseReset ? 0 : rnd();
            l.gate = c.keymode == 2 ? std::sqrt(clampf(i ? vel * 1.25f - 0.2f : 1.15f - vel, 0.0f, 1.0f)) : 1.0f;    // Touch: soft A, hard B
            l.on = use[i] && l.gate > 0;
            if (l.on) l.fe.st = l.ae.st = l.me.st = 1;
        }
        for (auto& q : z) q = Lanes{};
        out = Ramp{};
        age = 0; fresh = true;
    }
    static float step(EnvState& e, const Env& s) {
        if (e.st == 1) { e.v += s.atk * (1.3f - e.v); if (e.v >= 1) { e.v = 1; e.st = 2; } }
        else if (e.st == 2) e.v += s.dec * (s.sus - e.v);
        else if (e.st == 3) { e.v += s.rel * (0 - e.v); if (e.v < 1e-4f) { e.v = 0; e.st = 0; } }
        return e.v;
    }

    void tick(const Ctl& c, const Controls& kc) {
        if (fade > 0) {
            if (--fade > 0) {
                float t[4];
                for (int i = 0; i < 4; i++) t[i] = out.now.v[i] * (1 - 1.0f / fade);
                out.to(t, false);
                G.hold(); D.hold(); in0.hold(); in1.hold();
                for (auto& l : lay) { l.amp *= 1 - 1.0f / fade; for (auto& o : l.osc) o.dat = 0; }
                return;
            }
            const bool gone = next.off;
            begin(c, next);
            if (gone) { down = false; releasing = true; for (auto& l : lay) for (EnvState* e : {&l.fe, &l.ae, &l.me}) if (e->st) e->st = 3; }
        }
        const Rom& R = rom();
        pitch += glideCoef * (target - pitch);
        const bool roll = (age & 255) == 0;
        float tG[4], tD[4], t0[4], t1[4], tO[4];
        for (int i = 0; i < 4; i++) { tG[i] = G.now.v[i]; tD[i] = D.now.v[i]; t0[i] = t1[i] = tO[i] = 0; }
        for (int i = 0; i < NLAY; i++) {
            Layer& l = lay[i];
            if (!l.on) continue;
            const LayerSet& s = c.lay[i];
            float* m = l.src;
            // the LFO
            float was = l.lph;
            if (s.lfo.locked) l.lph = float(s.lfo.song - std::floor(s.lfo.song)); else { l.lph += s.lfo.inc; l.lph -= std::floor(l.lph); }
            if (l.lph < was || age == 0) l.lrnd = 2 * rnd() - 1;
            float p = l.lph, y;
            switch (s.lshape) {
            case 0: y = p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4; break;
            case 1: y = fastSin(p); break;
            case 2: y = 2 * p - 1; break;
            case 3: y = 1 - 2 * p; break;
            case 4: y = p < 0.5f ? 1.0f : -1.0f; break;
            case 5: y = p < 0.5f ? 1 - fastSin(0.25f + p * 0.5f) : 1 - fastSin(0.75f - p * 0.5f); y = 2 * clampf(y, 0.0f, 1.0f) - 1; break;     // Rise: slow, then sudden
            default: y = l.lrnd; break;
            }
            if (s.ldelay > 0) y *= std::min(1.0f, age / s.ldelay);
            l.lval += (s.lshape == 0 || s.lshape == 1 ? 1.0f : 0.6f) * (y - l.lval);
            m[1] = l.lval;
            // the noise generator: a new level every step; Smooth wanders from one to the next
            was = l.nph;
            if (s.noise.locked) l.nph = float(s.noise.song - std::floor(s.noise.song)); else { l.nph += s.noise.inc; l.nph -= std::floor(l.nph); }
            if (l.nph < was || age == 0) { l.na = age == 0 ? 2 * rnd() - 1 : l.nb; l.nb = 2 * rnd() - 1; }
            float t = l.nph * l.nph * (3 - 2 * l.nph);
            m[2] += 0.5f * (lerp(l.na, lerp(l.na, l.nb, t), s.nsmooth) - m[2]);
            m[3] = step(l.me, s.me); m[4] = step(l.fe, s.fe);
            const float ae = step(l.ae, s.ae);
            m[5] = ae; m[6] = vel; m[7] = clampf((pitch - 60.0f) * (1.0f / 36.0f), -1.0f, 1.0f);
            m[8] = kc.wheel; m[9] = kc.pressure; m[10] = c.wild; m[11] = random;

            const float push = c.scan + s.scan.sum(m) + c.wheelScan * kc.wheel + c.pressScan * kc.pressure + c.arpScan * scanPush;
            const float base = pitch + kc.bend * c.bendRange + 12.0f * c.octave + 24.0f * s.pitch.sum(m) + 0.8f * c.wheelVib * kc.wheel * fastSin(age * 5.6f * TICK / c.sr);
            static const float spread[2][2] = {{-1.0f, 0.75f}, {0.5f, -0.6f}};
            for (int o = 0; o < 2; o++) {
                OscState& q = l.osc[o];
                if (roll) q.driftTo = 2 * rnd() - 1;
                q.driftNow += 0.02f * (q.driftTo - q.driftNow);
                const float pn = base + s.tune[o] + spread[i][o] * c.shimmer * 0.35f + 0.14f * c.drift * q.driftNow;
                const float hz = clampf(440.0f * std::exp2((pn - 69.0f) * (1.0f / 12.0f)), 1.0f, 0.45f * c.sr);
                q.inc = uint32_t(double(hz) / c.sr * 4294967296.0);
                const float room = 0.49f * c.sr / hz;
                int k = 0;
                while (k < NLEV - 1 && Rom::harmonics(k) > room) k++;
                if (q.level >= 0 && k == q.level + 1 && Rom::harmonics(q.level) <= room * 1.1f) k = q.level;
                else if (q.level >= 0 && k == q.level - 1 && Rom::harmonics(k) > room * 0.93f) k = q.level;
                q.level = k; q.bits = R.bits[k]; q.span = R.span[k]; q.t = R.at(s.wave[o], k);
                const float to = clampf(s.frame[o] + push, 0.0f, 1.0f) * float(NF - 1);
                if (fresh) q.at = to;
                q.dat = (to - q.at) * (1.0f / TICK);
            }
            float oct = 8.0f * s.fenv * m[4] + 5.0f * s.fa * m[s.fs] + s.fkey * (pitch - 60.0f) * (1.0f / 12.0f) + 4.0f * c.bright + 4.0f * c.pressBright * kc.pressure;
            const float fc = clampf(s.cut * std::exp2(clampf(oct, -12.0f, 12.0f)), 16.0f, 0.45f * c.sr);
            const float g = std::tan(kPi * fc / c.sr), G1 = g / (1 + g);
            l.kNow = fresh ? s.kres : l.kNow + 0.3f * (s.kres - l.kNow);
            const float ampTo = ae * ae * s.level * l.gate * (1 - s.vel + s.vel * vel * vel) * (c.mono ? 1.1f : 0.62f);
            const float pan = clampf(s.pan * flip + panPush, -1.0f, 1.0f) * 0.125f + 0.125f, w = 0.5f * s.apart * flip, o = s.drvOut * ampTo * 1.41421356f;
            const int a = 2 * i, b = a + 1;                  // this layer's left and right lane
            tG[a] = tG[b] = G1; tD[a] = tD[b] = 1.0f / (1 + l.kNow * G1 * G1 * G1 * G1);
            res.v[a] = res.v[b] = l.kNow;
            const float x = s.drvIn * (1 + 0.3f * l.kNow);
            t0[a] = x * s.gain[0] * (1 + w); t0[b] = x * s.gain[0] * (1 - w);
            t1[a] = x * s.gain[1] * (1 - w); t1[b] = x * s.gain[1] * (1 + w);
            tO[a] = o * fastSin(pan + 0.25f); tO[b] = o * fastSin(pan);
            l.amp = ampTo;
        }
        G.to(tG, fresh); D.to(tD, fresh); in0.to(t0, fresh); in1.to(t1, fresh); out.to(tO, false);
        age++;
        fresh = false;
    }

    // One tick of an oscillator: two points of the frame before the place, two of the one after. Whole numbers up to the
    // last step, which is quick on every ARM.
    static void read(OscState& q, float grain, bool smooth, float* o) {
        constexpr int kP = 20;                      // the place, 0..15 with 20 bits of fraction
        const int sh = 32 - q.bits, fs = sh - 14, span = q.span;
        const int32_t top = int32_t(NF - 1) << kP;
        const float end = clampf(q.at + q.dat * TICK, 0.0f, float(NF - 1));
        int32_t at = std::min(top, int32_t(clampf(q.at, 0.0f, float(NF - 1)) * float(1 << kP)));
        const int32_t dat = (std::min(top, int32_t(end * float(1 << kP))) - at) / TICK;
        uint32_t ph = q.ph;
        const uint32_t inc = q.inc;
        const int16_t* t = q.t;
        const float unit = 1.0f / (16384.0f * 32768.0f);
        if (smooth) {
            for (int n = 0; n < TICK; n++) {
                ph += inc; at += dat;
                const int k = std::min(at >> kP, int32_t(NF - 2));
                const int16_t *a = t + k * span + (ph >> sh), *b = a + span;
                const int32_t f = int32_t((ph >> fs) & 16383u);
                const float ya = float(a[0] * 16384 + f * (a[1] - a[0])), yb = float(b[0] * 16384 + f * (b[1] - b[0]));
                o[n] = (ya + float(at - (k << kP)) * (1.0f / float(1 << kP)) * (yb - ya)) * unit;
            }
        } else {
            for (int n = 0; n < TICK; n++) {
                ph += inc; at += dat;
                const int16_t* a = t + ((at + (1 << (kP - 1))) >> kP) * span + (ph >> sh);
                o[n] = float(a[0] * 16384 + int32_t((ph >> fs) & 16383u) * (a[1] - a[0])) * unit;
            }
        }
        if (grain > 0) {                            // the same frame through a coarse 8-bit, 128-point window
            uint32_t p = q.ph;
            const int16_t* a = t + (at >> kP) * span;
            for (int n = 0; n < TICK; n++) {
                p += inc;
                o[n] += grain * (float(a[(p >> 25) << (q.bits - 7)] >> 9) * (1.0f / 64.0f) + (1.0f / 128.0f) - o[n]);
            }
        }
        q.ph = ph; q.at = end;
    }
    static V4 knee4(V4 x) {                         // knee() of gz_core.h, four at once
        const V4 zero = {0, 0, 0, 0}, half = {.5f, .5f, .5f, .5f}, cap = {1.5f, 1.5f, 1.5f, 1.5f};
        const V4 a = x < zero ? -x : x, over = a - half, e = over > zero ? over : zero, tw = e + e, t = tw < cap ? tw : cap;
        const V4 y = (a < half ? a : half) + 0.5f * (t - (4.0f / 27.0f) * t * t * t);
        return x < zero ? -y : y;
    }

    void render(const Ctl& c, const Controls& kc, float* L, float* R) {      // always TICK samples
        tick(c, kc);
        float o[4][TICK];
        V4 tap[5];                                  // how much of the filter's way in and of each stage comes out
        for (int n = 0; n < NLAY; n++) {
            Layer& l = lay[n];
            const LayerSet& s = c.lay[n];
            const int a = 2 * n;
            for (int k = 0; k < 2; k++)
                if (l.on && (s.gain[k] > 1e-4f || std::fabs((k ? in1 : in0).now.v[a]) > 1e-4f)) read(l.osc[k], c.grain, c.smooth, o[a + k]);
                else std::fill(o[a + k], o[a + k] + TICK, 0.0f);
            static const float kTap[4][5] = {{0, 0, 0, 0, 1}, {0, 0, 1, 0, 0}, {0, 0, 4, -8, 4}, {1, -2, 1, 0, 0}};
            for (int k = 0; k < 5; k++) tap[k][a] = tap[k][a + 1] = kTap[s.ftype & 3][k];
        }
        V4 s0 = z[0].get(), s1 = z[1].get(), s2 = z[2].get(), s3 = z[3].get();
        V4 g = G.now.get(), d = D.now.get(), i0 = in0.now.get(), i1 = in1.now.get(), y = out.now.get();
        const V4 dg = G.step.get(), dd = D.step.get(), di0 = in0.step.get(), di1 = in1.step.get(), dy = out.step.get(), k = res.get();
        const V4 one = {1, 1, 1, 1}, tiny = {1e-18f, 1e-18f, 1e-18f, 1e-18f};
        for (int i = 0; i < TICK; i++) {
            g += dg; d += dd; i0 += di0; i1 += di1; y += dy;
            const V4 a = {o[0][i], o[0][i], o[2][i], o[2][i]}, b = {o[1][i], o[1][i], o[3][i], o[3][i]};
            const V4 g2 = g * g;
            const V4 back = (g2 * g * s0 + g2 * s1 + g * s2 + s3) * (one - g);
            const V4 u = knee4((a * i0 + b * i1 + tiny - k * back) * d);
            V4 v = (u - s0) * g; const V4 y1 = v + s0; s0 = y1 + v;
            v = (y1 - s1) * g; const V4 y2 = v + s1; s1 = y2 + v;
            v = (y2 - s2) * g; const V4 y3 = v + s2; s2 = y3 + v;
            v = (y3 - s3) * g; const V4 y4 = v + s3; s3 = y4 + v;
            const V4 q = (tap[0] * u + tap[1] * y1 + tap[2] * y2 + tap[3] * y3 + tap[4] * y4) * y;
            L[i] += q[0] + q[2]; R[i] += q[1] + q[3];
        }
        z[0].put(s0); z[1].put(s1); z[2].put(s2); z[3].put(s3);
        G.now.put(g); D.now.put(d); in0.now.put(i0); in1.now.put(i1); out.now.put(y);
        for (auto& l : lay)
            if (l.on && !l.sounding() && fade == 0) l.on = false;
    }
};
} // namespace gz
