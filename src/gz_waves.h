// Glimmerz wave ROM: 24 scanning waves of sixteen frames, built from formulas when the first instance loads (never in
// process()). Original code and original waves (MIT): every frame is a list of harmonics worked out here from its place t
// in the row (0 the first frame, 1 the last); nothing is copied from any instrument's ROM.
//
// Neighbouring frames keep their harmonics in step, so reading between two of them is a real in-between sound. Each frame
// is kept as sixteen tables, one every half octave, holding only the harmonics that still fit under half the sample rate;
// they are drawn finely enough (16 to 32 points for a cycle of the highest harmonic) to be read along straight lines.
// 16-bit, about 16 MB, shared by every instance.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace gz {
constexpr int NWAVES = 24, NF = 16, NLEV = 16, HMAX = 256;

struct Rom {
    std::vector<int16_t> data;
    int offset[NLEV], bits[NLEV], span[NLEV], stride = 0;      // span: points from one frame to the next
    static int sizeOf(int k) { return k < 3 ? 4096 : k < 5 ? 2048 : k < 7 ? 1024 : k < 9 ? 512 : 256; }
    static int harmonics(int k) {
        static const int h[NLEV] = {256, 181, 128, 90, 64, 45, 32, 22, 16, 11, 8, 5, 4, 3, 2, 1};
        return h[k];
    }
    const int16_t* at(int wave, int level) const { return data.data() + size_t(wave) * stride + offset[level]; }

    // in place, n a power of two; sign +1: sum of x[k] e^{+i 2 pi k n / N}
    static void fft(double* re, double* im, int n, int sign) {
        for (int i = 1, j = 0; i < n; i++) {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
        }
        const double pi = 3.14159265358979323846;
        static const std::vector<double> turn = [&] { std::vector<double> t(2 * 8192); for (int k = 0; k < 8192; k++) { t[2 * k] = std::cos(pi * k / 8192); t[2 * k + 1] = std::sin(pi * k / 8192); } return t; }();
        for (int len = 2; len <= n; len <<= 1) {          // n up to 16384
            const int hop = 16384 / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < len / 2; k++) {
                    const int a = i + k, b = a + len / 2;
                    const double cr = turn[2 * k * hop], ci = sign * turn[2 * k * hop + 1];
                    const double xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
                    re[b] = re[a] - xr; im[b] = im[a] - xi;
                    re[a] += xr; im[a] += xi;
                }
        }
    }

    // One wave's harmonics: x(t) = sum of C[h] cos(2 pi h t) + S[h] sin(2 pi h t).
    struct Spec {
        double C[HMAX + 1], S[HMAX + 1];
        uint32_t seed = 1;
        void clear() { for (int h = 0; h <= HMAX; h++) C[h] = S[h] = 0; }
        void s(int h, double a) { if (h >= 1 && h <= HMAX) S[h] += a; }
        void c(int h, double a) { if (h >= 1 && h <= HMAX) C[h] += a; }
        double rnd() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) * (1.0 / 16777216.0); }
        void any(int h, double a) {                       // a harmonic at a random phase
            double p = 2 * 3.14159265358979323846 * rnd();
            c(h, a * std::cos(p)); s(h, a * std::sin(p));
        }
        void list(std::initializer_list<std::pair<int, double>> l) { for (auto& q : l) s(q.first, q.second); }
        // a saw whose harmonics are weighed by `weight(h)`
        template <class F> void saw(F weight, int top = HMAX) { for (int h = 1; h <= top; h++) s(h, weight(h) / h); }
        // drawn in time (2048 points), then analysed
        template <class F> void drawn(F shape) {
            static const int N = 2048;
            std::vector<double> re(N), im(N, 0.0);
            for (int n = 0; n < N; n++) re[n] = shape((n + 0.5) / N);
            fft(re.data(), im.data(), N, -1);
            for (int h = 1; h <= HMAX; h++) { C[h] = 2 * re[h] / N; S[h] = -2 * im[h] / N; }
        }
    };

    static double mix(double a, double b, double t) { return a + (b - a) * t; }
    static void recipe(int w, double t, Spec& z) {
        const double pi = 3.14159265358979323846;
        auto bump = [](double h, double at, double wide) { double d = (h - at) / wide; return std::exp(-d * d); };
        auto low = [](double h, double c, double slope) { return 1 / (1 + std::pow(h / c, slope)); };
        auto place = [&](double x) { return bump(t, x, 0.22); };       // one of several things, loudest at place x in the row
        // a mouth moving along five vowels; sharp makes it a machine's
        auto mouth = [&](double at, double sharp, bool breath) {
            static const double f[5][3] = {{2.4, 5.6, 19}, {3.6, 6.8, 20}, {5.8, 9.2, 21}, {4.2, 14, 22}, {2.3, 18, 24}};
            static const double a[5][2] = {{.26, .05}, {.45, .08}, {.65, .2}, {.5, .28}, {.42, .3}};
            double x = at * 3.999; int i = int(x); x -= i;
            double f1 = mix(f[i][0], f[i + 1][0], x), f2 = mix(f[i][1], f[i + 1][1], x), f3 = mix(f[i][2], f[i + 1][2], x);
            double a2 = mix(a[i][0], a[i + 1][0], x), a3 = mix(a[i][1], a[i + 1][1], x);
            for (int h = 1; h <= 110; h++) {
                double v = (0.05 / sharp + bump(h, f1, (1 + .1 * f1) / sharp) + a2 * bump(h, f2, (1.2 + .09 * f2) / sharp) + a3 * bump(h, f3, (1.6 + .09 * f3) / sharp)) * std::pow(double(h), -0.28);
                if (breath) z.any(h, v); else z.s(h, v);
            }
        };
        z.clear();
        z.seed = 7331u * uint32_t(w + 1);          // the same for all frames of a wave: random phases stay put along the row
        const double c = 1.2 * std::pow(60.0, t);  // 1.2 ... 72: an opening corner
        switch (w) {
        case 0: z.saw([&](int h) { return low(h, c, 4); }); break;                                            // Tide: a saw, dark to open
        case 1: z.saw([&](int h) { return low(h, c, 4) + 3.2 * bump(h, c, 0.5 + .15 * c); }); break;           // Opener: the same with a ringing corner
        case 2: for (int h = 1; h <= HMAX; h++) z.c(h, std::sin(pi * h * mix(0.5, 0.035, t)) / h); break;      // Pulsar: square to needle
        case 3: mouth(t, 1.0, false); break;                                                                   // Vowel Walk
        case 4: z.s(1, 0.4); mouth(t, 0.7, true); break;                                                       // Choir Turn
        case 5: {                                                                                              // Bell Bloom: partials light up from the bottom
            static const int h[] = {1, 3, 4, 7, 10, 13, 17, 22, 28, 35, 43};
            for (int i = 0; i < 11; i++) z.s(h[i], std::pow(0.82, i) / (1 + std::exp((i - 1 - 10 * t) * 1.6)));
            break;
        }
        case 6: {                                                                                              // Glasswork: each partial has its moment
            static const int h[] = {5, 9, 12, 19, 26, 31, 40, 47};
            z.s(1, 1);
            for (int i = 0; i < 8; i++) z.s(h[i], 0.5 * bump(t, i / 7.0, 0.17));
            break;
        }
        case 7: { double d = 0.5 * std::pow(0.05, t); for (int h = 1; h <= HMAX; h++) z.s(h, std::cos(pi * h * d) / h + (h == 1 ? .3 : 0)); break; }   // Comb Drift
        case 8: for (int k = 0; k < 7; k++) z.s(1 << k, bump(k, 6 * t, 1.1) + (k == 0 ? .25 : 0)); break;       // Octave Stair
        case 9: for (int h = 1; h <= HMAX; h++) z.s(h, (h & 1 ? 1.0 : t * t) / h); break;                       // Hollow Fill: square to saw
        case 10: for (int h = 1; h <= HMAX; h++) z.s(h, (0.08 + 0.5 + 0.5 * std::cos(2 * pi * (1.4 * std::log2(double(h)) - 2 * t))) / std::pow(double(h), .85)); break;   // Ripple
        case 11: z.saw([&](int h) { return .2 + 4 * bump(h, mix(3, 24, t), 1.6) + 4 * bump(h, mix(20, 2, t), 1.6); }, 200); break;   // Twin Peaks
        case 12: z.drawn([&](double p) { double s = std::sin(2 * pi * p); return std::tanh((0.6 + 7 * t) * (s + 0.55 * t)) - std::tanh((0.6 + 7 * t) * 0.55 * t); }); break;   // Reed Bend
        case 13: z.s(1, 1); for (int h = 2; h <= 90; h++) z.s(h, t * t / std::pow(double(h), 1.2)); z.s(14, .35 * (1 - t)); z.s(15, .14 * (1 - t)); z.s(21, .1 * (1 - t)); break;   // Tine Melt
        case 14: { static const int h[] = {1, 2, 3, 4, 6, 8, 10, 12, 16}; for (int i = 0; i < 9; i++) z.s(h[i], std::pow(.88, i) * std::min(1.0, std::max(0.0, 9 * t - i + 1))); break; }   // Organ Pull
        case 15: z.drawn([&](double p) { return std::sin((0.35 + 2.9 * t) * pi * std::sin(2 * pi * p)); }); break;   // Fold
        case 16: z.drawn([&](double p) { double k = mix(0.5, 0.015, t), q = p < k ? 0.5 * p / k : 0.5 + 0.5 * (p - k) / (1 - k); return std::cos(2 * pi * q); }); break;   // Skew
        case 17: z.s(1, .5); for (int h = 2; h <= 60; h++) z.s(h, bump(h, mix(2.5, 34, t * t), 1.5 + 2.5 * t) * .8); break;   // Prism
        case 18: z.s(1, 1 - .7 * t); for (int h = 2; h <= 180; h++) z.any(h, .5 * t * low(h, 6 + 120 * t, 3) / std::sqrt(double(h)) * (.4 + z.rnd())); break;   // Static Rise
        case 19: mouth(std::floor(t * 7.99) / 7.0, 2.6, false); break;                                          // Robot Talk: the mouth jumps
        case 20: {                                                                                             // Metal Ladder: a window climbing odd partials
            static const int h[] = {1, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43};
            for (int i = 0; i < 14; i++) z.s(h[i], bump(i, 12 * t, 2.2) + (i == 0 ? .3 : 0));
            break;
        }
        case 21: z.s(1, 1); z.s(2, .9 * place(.35) + .3 * t); z.s(3, .8 * place(.7) + .3 * t); for (int h = 4; h <= 40; h++) z.s(h, 1.2 * t * t * t / h); break;   // Sub Swell
        case 22: z.drawn([&](double p) { double n = mix(9, 0.8, std::sqrt(t)); return std::floor(n * std::sin(2 * pi * p) + 0.5) / n; }); break;   // Shatter
        default: for (int h = 1; h <= 120; h++) z.any(h, (h == 1 ? .8 : 0) + (bump(std::log2(double(h)), 6 * t, .9) + .7 * bump(std::log2(double(h)), 6 - 5 * t, .7)) / std::pow(double(h), .35)); break;   // Aurora
        }
    }

    Rom() {
        stride = 0;
        for (int k = 0; k < NLEV; k++) {
            offset[k] = stride;
            int b = 0;
            while ((1 << b) < sizeOf(k)) b++;
            bits[k] = b; span[k] = sizeOf(k) + 1;
            stride += NF * span[k];
        }
        data.assign(size_t(NWAVES) * stride, 0);
        std::vector<double> re(4096), im(4096);
        Spec* z = new Spec[2];                    // too big for the stack; this runs once, before any audio
        for (int w = 0; w < NWAVES; w++)
            for (int f = 0; f < NF; f += 2) {     // two frames in one transform: one comes out real, the other imaginary
                recipe(w, f / double(NF - 1), z[0]);
                recipe(w, (f + 1) / double(NF - 1), z[1]);
                double scale[2] = {1, 1};
                for (int k = 0; k < NLEV; k++) {
                    const int n = sizeOf(k), top = harmonics(k);
                    std::fill(re.begin(), re.begin() + n, 0.0); std::fill(im.begin(), im.begin() + n, 0.0);
                    for (int h = 1; h <= top; h++) {
                        const double ar = 0.5 * z[0].C[h], ai = -0.5 * z[0].S[h], br = 0.5 * z[1].C[h], bi = -0.5 * z[1].S[h];
                        re[h] += ar - bi; im[h] += ai + br; re[n - h] += ar + bi; im[n - h] += br - ai;
                    }
                    fft(re.data(), im.data(), n, +1);
                    for (int q = 0; q < 2; q++) {
                        const double* x = q ? im.data() : re.data();
                        if (k == 0) {             // every frame equally loud (RMS), none over full scale
                            double sum = 0, peak = 0;
                            for (int i = 0; i < n; i++) { sum += x[i] * x[i]; peak = std::max(peak, std::fabs(x[i])); }
                            scale[q] = 32000.0 * std::min(0.26 / (std::sqrt(sum / n) + 1e-12), 0.92 / (peak + 1e-12));
                        }
                        int16_t* t = data.data() + size_t(w) * stride + offset[k] + (f + q) * span[k];
                        for (int i = 0; i < n; i++) t[i] = int16_t(std::lround(std::max(-32767.0, std::min(32767.0, x[i] * scale[q]))));
                        t[n] = t[0];
                    }
                }
            }
        delete[] z;
    }
};
inline const Rom& rom() { static const Rom r; return r; }
} // namespace gz
