// Glimmerz engine probe: runs the real plugin class with no host.   build/probe [part]  (tools/probe.py runs them all)
// Checks the pitch, how clean the waves are along the whole row, that the frames move the tone, the filter, that every source
// reaches scan, pitch and filter, the key modes, all 32 arpeggiator patterns (timing, ends, no stuck notes, song lock), every
// factory program (finite, bounded, audible, balanced, ends after release), the live pictures' limits, played-again notes, a
// random stress run at three sample rates, and prints how fast it runs. Writes build/levels_*.txt and build/waves.json.
#define GC_PLUGIN_ENTRY(X)
#include "../src/Glimmerz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using E = mpc::MidiEvent;
using Stopwatch = std::chrono::steady_clock;

static void check(bool ok, const char* label) {
    if (!ok) { std::fprintf(stderr, "FAIL %s\n", label); std::exit(1); }
}
static Glimmerz* plugin;
static float L[512], R[512], *out[] = {L, R};
static double rate = 44100, spent = 0, bpm = 120, ppq = 0;
static bool playing = false;
static long rendered = 0;
static std::vector<float> tape;      // interleaved, when recording
static bool record = false;

static void block(int n, std::initializer_list<E> events = {}) {
    mpc::ProcessContext c;
    c.outputs = out; c.numOutputs = 2; c.numFrames = n;
    c.midi = events.begin(); c.numMidiEvents = int(events.size());
    c.sampleRate = rate;
    c.transport.valid = true; c.transport.tempoValid = true; c.transport.bpm = bpm;
    c.transport.playing = playing; c.transport.ppqValid = playing; c.transport.ppqPos = ppq;
    auto start = Stopwatch::now();
    plugin->process(c);
    spent += std::chrono::duration<double>(Stopwatch::now() - start).count();
    rendered += n;
    if (playing) ppq += n * bpm / (60.0 * rate);
    for (int j = 0; j < n; j++) {
        check(std::isfinite(L[j]) && std::isfinite(R[j]), "finite");
        check(std::fabs(L[j]) <= 1.0f && std::fabs(R[j]) <= 1.0f, "bounded");
        if (record) { tape.push_back(L[j]); tape.push_back(R[j]); }
    }
}
static void fresh(int program) {
    delete plugin;
    plugin = new Glimmerz();
    plugin->prepare(rate, 512);
    plugin->setProgram(program);
    plugin->reset();
    playing = false; ppq = 0;
}
static void setp(int id, float v) { plugin->set(id, v); }
static void wav(const char* path) {
    FILE* f = std::fopen(path, "wb");
    check(f, "wav file");
    uint32_t bytes = uint32_t(tape.size() * 2), sr = uint32_t(rate);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 4, 1, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(2);
    u32(sr); u32(sr * 4); u16(4); u16(16); std::fwrite("data", 4, 1, f); u32(bytes);
    for (float s : tape) { int16_t v = int16_t(std::lround(clampf(s, -1, 1) * 32767)); std::fwrite(&v, 2, 1, f); }
    std::fclose(f);
}
static int programCalled(const char* name) {
    for (int i = 0; i < plugin->numPrograms(); i++)
        if (!std::strcmp(plugin->programName(i), name)) return i;
    check(false, name);
    return 0;
}
// One oscillator of layer A alone, the filter wide open, nothing moving, no effects.
static void bare(int wave = 0, float frame = 100) {
    fresh(programCalled("Plain Tide"));
    setp(kvolume, -6); setp(ka1wave, float(wave)); setp(ka1frame, frame); setp(kvoices, 2);
}
static double measureHz(double seconds) {
    double first = -1, last = -1; int n = 0; float prev = 0; long pos = 0;
    for (int s = 0; s < int(seconds * rate); s += 128) {
        block(128);
        for (int i = 0; i < 128; i++, pos++) {
            if (prev <= 0 && L[i] > 0) {
                double t = pos - 1 + (0 - prev) / double(L[i] - prev);
                if (first < 0) first = t; else { last = t; n++; }
            }
            prev = L[i];
        }
    }
    return n ? n * rate / (last - first) : 0;
}
static std::vector<double> capture(int N) {
    std::vector<double> x(N);
    for (int s = 0; s < N; s += 64) { block(64); for (int i = 0; i < 64; i++) x[s + i] = L[i]; }
    return x;
}
static void skip(double seconds) { for (int s = 0; s < int(seconds * rate); s += 64) block(64); }
static double power(const std::vector<double>& x, double hz) {       // Blackman-Harris window, one DFT bin
    const double pi = 3.14159265358979323846;
    int N = int(x.size());
    double re = 0, im = 0, w = 2 * pi * hz / rate;
    for (int i = 0; i < N; i++) {
        double a = 2 * pi * i / N, v = x[i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a));
        re += v * std::cos(w * i); im -= v * std::sin(w * i);
    }
    return re * re + im * im;
}
static double energy(const std::vector<double>& x) { double e = 0; for (double v : x) e += v * v; return e / x.size(); }

static double hz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }
static std::vector<double> held(int note, int N = 16384) {
    block(64, {E::noteOn(0, note, 100)});
    skip(0.25);
    return capture(N);
}
static double db(double p) { return 10 * std::log10(p + 1e-30); }
// Power of every bin at once (the same Blackman-Harris window, then an FFT).
static std::vector<double> spectrum(const std::vector<double>& x) {
    const double pi = 3.14159265358979323846;
    const int N = int(x.size());
    std::vector<double> re(N), im(N, 0.0);
    for (int i = 0; i < N; i++) { double a = 2 * pi * i / N; re[i] = x[i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a)); }
    Rom::fft(re.data(), im.data(), N, -1);
    std::vector<double> p(N / 2);
    for (int i = 0; i < N / 2; i++) p[i] = re[i] * re[i] + im[i] * im[i];
    return p;
}
// power between the harmonics of f0, next to the power on them
static double between(const std::vector<double>& x, double f0) {
    const int N = int(x.size());
    const auto p = spectrum(x);
    double on = 0, off = 0;
    for (int bin = 8; bin < N / 2; bin++) {
        const double f = bin * rate / N, nearest = std::round(f / f0) * f0;
        (std::fabs(f - nearest) < 8 * rate / N ? on : off) += p[bin];
    }
    return db(off / on);
}

static void pitch() {
    bare();
    block(64, {E::noteOn(0, 69, 100)});
    skip(0.1);
    double f = measureHz(2);
    std::printf("A4: %.3f Hz\n", f);
    check(std::fabs(f - 440) < 0.05, "A4 is 440 Hz");
    for (int n : {33, 57, 81, 96}) {
        double worst = -200; int at = 0;
        for (int w = 0; w < NWAVES; w++)
            for (float fr : {0.0f, 53.0f, 100.0f}) {
                bare(w, fr);
                double b = between(held(n, n < 40 ? 16384 : 8192), hz(n));
                if (b > worst) { worst = b; at = w; }
            }
        std::printf("note %d: the roughest wave (%s) is %.1f dB between its harmonics\n", n, plugin->param(ka1wave).choices[at].c_str(), worst);
        check(worst < -55, "waves are clean");
    }
    // the place in the row moves the tone, smoothly, for every wave
    for (int w = 0; w < NWAVES; w++) {
        std::vector<double> prev; double moved = 0, big = 0;
        for (int fr = 0; fr <= 100; fr += 10) {
            bare(w, float(fr)); setp(kphase, 1);
            const auto p = spectrum(held(48, 4096));
            std::vector<double> m; double e = 0;
            for (int h = 1; h < 60; h++) { m.push_back(std::sqrt(p[std::min(2047, int(h * hz(48) * 4096 / rate + 0.5))])); e += m.back() * m.back(); }
            for (auto& v : m) v /= std::sqrt(e);
            if (!prev.empty()) { double d = 0; for (size_t i = 0; i < m.size(); i++) d += (m[i] - prev[i]) * (m[i] - prev[i]); moved += std::sqrt(d); big = std::max(big, std::sqrt(d)); }
            prev = m;
        }
        if (moved < 0.25) { std::printf("%s hardly moves (%.2f)\n", plugin->param(ka1wave).choices[w].c_str(), moved); check(false, "frames differ"); }
    }
    std::printf("frames: all %d waves change along their row\n", NWAVES);
}
static void filter() {
    auto level = [&](double cut, int note, float reso, int type) {
        bare(16, 0); setp(kacut, float(cut)); setp(kares, reso); setp(kaftype, float(type));      // Skew at its start: a sine
        return db(energy(held(note)));
    };
    double open = level(20000, 81, 0, 0), one = level(220, 81, 0, 0), two = level(110, 81, 0, 0);
    std::printf("filter: %.1f dB two octaves above the cutoff, %.1f dB an octave more\n", one - open, two - one);
    check(two - one < -20 && two - one > -26, "Low 24 is 24 dB an octave");
    check(level(3520, 57, 0, 3) - open < -30, "High takes the lows");
    double peak = level(880, 81, 100, 0) - level(880, 81, 0, 0);
    std::printf("resonance 100 lifts the cutoff by %.1f dB\n", peak);
    check(peak > 12, "Resonance peaks");
    bare(); setp(ka1frame, 0); setp(kalevel, 0); setp(kares, 100); setp(kafdrv, 100);
    check(db(energy(held(60))) < -80, "silent at level 0");
}
static void sources() {
    static const char* names[] = {"scan", "pitch", "filter"};
    static const int at[] = {kaws1, kaps1, kafs};
    auto play = [&](int s, int target, int amt) {
        bare(1, 40);
        setp(kphase, 1); setp(kvoices, 4);
        if (target == 2) setp(kacut, 700);
        setp(at[target], float(s)); setp(at[target] + 1, float(amt));
        setp(kafdec, 15000); setp(kafsus, 100); setp(kamatk, 1); setp(kamsus, 100); setp(kalrate, 0.3f); setp(kalshape, 2); setp(kanrate, 0.1f); setp(kansmooth, 0);
        setp(kwild, 80); setp(kpresscan, 0);
        E press = E::cc(0, 0, 0); press.data[0] = 0xD0; press.data[1] = 127;
        block(64, {E::cc(0, 1, 127), press});
        block(64, {E::noteOn(0, 72, 110)});
        skip(0.3);
        double e = 0, z = 0;
        auto x = capture(4096);
        for (int i = 1; i < 4096; i++) { e += x[i] * x[i]; z += std::fabs(x[i] - x[i - 1]); }
        int cross = 0; for (int i = 1; i < 4096; i++) cross += (x[i] > 0) != (x[i - 1] > 0);
        return std::array<double, 3>{e, z, double(cross)};
    };
    for (int t = 0; t < 3; t++) {
        auto none = play(0, t, 40);
        for (int s = 1; s < NSRC; s++) {
            auto y = play(s, t, 60);
            double change = std::fabs(std::log(y[0] / none[0])) + std::fabs(std::log(y[1] / none[1])) + std::fabs(y[2] - none[2]) / none[2];
            if (change < 0.02) { std::printf("source %d does not reach %s (%.3f)\n", s, names[t], change); check(false, "every source reaches every target"); }
        }
    }
    std::printf("sources: all eleven reach scan, pitch and filter\n");
}
static void keyModes() {
    auto layers = [&](int mode, int note, int vel) {
        fresh(programCalled("First Glimmer")); setp(kkeymode, float(mode)); setp(ksplit, 60); setp(kaaatk, 1); setp(kbaatk, 1); setp(kfmix1, 0); setp(kfmix2, 0);
        double r[2];
        for (int l = 0; l < 2; l++) { setp(kalevel, l ? 0.0f : 80.0f); setp(kblevel, l ? 80.0f : 0.0f); block(64, {E::noteOn(0, note, vel)}); skip(0.2); r[l] = db(energy(capture(4096))); block(64, {E::cc(0, 120, 0)}); skip(0.2); }
        return std::pair<bool, bool>{r[0] > -70, r[1] > -70};
    };
    auto is = [&](int m, int n, int v, bool a, bool b, const char* what) { check(layers(m, n, v) == std::make_pair(a, b), what); };
    is(0, 64, 100, true, true, "Layer plays both"); is(1, 50, 100, true, false, "Split: A below"); is(1, 60, 100, false, true, "Split: B from the split key");
    is(3, 64, 100, true, false, "Only A"); is(4, 64, 100, false, true, "Only B"); is(2, 64, 127, true, true, "Touch"); is(2, 64, 5, true, false, "Touch: soft is A");
    std::printf("key modes: Layer, Split, Touch, Only A and Only B play the right layers\n");
}
// Where notes begin: the level jumps up after a gap.
static std::vector<double> onsets(double seconds) {
    std::vector<double> at; double fast = 0; bool quiet = true; long pos = 0;
    for (int s = 0; s < int(seconds * rate); s += 64) {
        block(64);
        double e = 0; for (int i = 0; i < 64; i++) e = std::max(e, double(std::fabs(L[i]) + std::fabs(R[i])));
        fast = e;
        if (quiet && fast > 0.02) { at.push_back((pos + 32) / rate); quiet = false; }
        if (fast < 0.004) quiet = true;
        pos += 64;
    }
    return at;
}
static void arps() {
    auto set = [&](int pattern) {
        bare(); setp(karpon, 1); setp(karppat, float(pattern)); setp(karprate, 5); setp(karpgate, 40); setp(karpaccent, 0); setp(kaarel, 5); setp(kvoices, 4);
    };
    for (int p = 0; p < kPatterns; p++) {
        set(p); setp(karpoct, 2); setp(karpaccent, 100); setp(karpscan, 100);
        block(64, {E::noteOn(0, 48, 100), E::noteOn(0, 52, 100), E::noteOn(0, 55, 100)});
        double e = 0; for (int k = 0; k < 5; k++) { skip(0.4); e += energy(capture(8192)); }
        check(e > 1e-4, "every pattern sounds");
        block(64, {E::noteOff(0, 48), E::noteOff(0, 52), E::noteOff(0, 55)});
        skip(1.5);
        check(energy(capture(1024)) < 1e-9, "every pattern ends when the keys go up");
    }
    set(0);
    block(64, {E::noteOn(0, 60, 100)});
    auto t = onsets(3);
    check(t.size() >= 23 && t.size() <= 25, "sixteenths at 120 bpm: eight a second");
    for (size_t i = 1; i < t.size(); i++) check(std::fabs(t[i] - t[i - 1] - 0.125) < 0.004, "even steps");
    set(0); setp(karpswing, 50);
    block(64, {E::noteOn(0, 60, 100)});
    t = onsets(3);
    check(std::fabs(t[1] - t[0] - 0.15625) < 0.005 && std::fabs(t[2] - t[0] - 0.25) < 0.005, "Swing holds the off-beat back");
    // song lock: started a little after a step, the notes still land on the grid
    set(0); playing = true; ppq = 0.02;
    block(64, {E::noteOn(0, 60, 100)});
    double start = 0.02;
    t = onsets(3);
    for (size_t i = 1; i < t.size(); i++) { double b = (start + t[i] * 2) / 0.25; check(std::fabs(b - std::round(b)) < 0.05, "steps land on the song's grid"); }
    playing = false;
    // Hold keeps going, and a new hand replaces the chord
    set(0); setp(karphold, 1);
    block(64, {E::noteOn(0, 60, 100)}); block(64, {E::noteOff(0, 60)}); skip(1);
    check(onsets(1).size() >= 7, "Hold keeps playing");
    block(64, {E::noteOn(0, 72, 100)}); block(64, {E::noteOff(0, 72)}); skip(0.5);
    auto x = capture(16384); check(power(x, hz(72)) > 100 * power(x, hz(60)), "a new hand replaces the held chord");
    setp(karphold, 0); skip(1); check(energy(capture(1024)) < 1e-9, "Hold off lets go");
    // Arp Plays Layer A: the keys hold layer B
    fresh(programCalled("Three Lanes"));
    block(64, {E::noteOn(0, 48, 100), E::noteOn(0, 55, 100)}); skip(1); block(64, {E::noteOff(0, 48), E::noteOff(0, 55)}); skip(25);
    check(energy(capture(1024)) < 1e-9, "both layers end");
    std::printf("arpeggiator: 32 patterns, timing, swing, song lock, Hold and split layers passed\n");
}
static void display() {
    fresh(programCalled("Frame Rider"));
    float last[Count];
    auto snap = [&] { for (int j = kSound; j < Count; j++) last[j] = plugin->get(j); };
    auto changed = [&] { int n = 0; for (int j = kSound; j < Count; j++) n += plugin->get(j) != last[j]; return n; };
    snap();
    block(128, {E::noteOn(0, 60, 100)});
    for (int s = 0; s < int(1.9 * rate); s += 128) block(128);
    check(changed() == 0, "display quiet for 2 s after a load");
    int most = 0, total = 0;
    for (int s = 0; s < int(6 * rate); s += 128) {
        snap(); block(128); int n = changed(); most = std::max(most, n); total += n;
        for (int q = kSound; q < Count; q++) { float f = plugin->get(q) * (q == klivestep ? 16 : 30); check(std::fabs(f - std::round(f)) < 1e-3f && f >= 0 && f <= 30, "pictures sit on their frames"); }
    }
    std::printf("display: %d reports in 6 s of playing, at most %d in a block\n", total, most);
    check(total > 20 && most <= 2 && total <= 6 * 20 * 2, "display moves and stays inside its budget");
    block(128, {E::noteOff(0, 60)});
    for (int s = 0; s < int(5 * rate); s += 512) block(512);
    check(plugin->get(klivestep) == 0, "the step lamp goes out");
}
static void speed() {
    for (int what = 0; what < 4; what++) {
        fresh(programCalled("First Glimmer"));
        setp(karpon, 0); setp(kvoices, 4);
        if (what & 1) { setp(kfmix1, 0); setp(kfmix2, 0); setp(kftype1, 0); setp(kftype2, 0); }
        if (what & 2) setp(kkeymode, 3);
        block(128);
        for (int i = 0; i < 8; i++) block(128, {E::noteOn(0, 36 + 5 * i, 100)});
        spent = 0; rendered = 0;
        for (int s = 0; s < int(3 * rate); s += 128) block(128);
        std::printf("speed: First Glimmer, %s layers, effects %s: %.2f %%\n", what & 2 ? "one of two" : "both", what & 1 ? "off" : "on", 100 * spent / (rendered / rate));
    }
    for (const char* name : {"First Glimmer", "Weather Front", "Night Ferry"}) {
        fresh(programCalled(name));
        setp(kvoices, 4); setp(karpon, 0);
        block(128);
        for (int i = 0; i < 8; i++) block(128, {E::noteOn(0, 36 + 5 * i, 100)});
        spent = 0; rendered = 0;
        for (int s = 0; s < int(6 * rate); s += 128) block(128);
        std::printf("speed: 8 voices of %s: %.2f %% of one core of this computer\n", name, 100 * spent / (rendered / rate));
    }
}
// The wave shapes, for the pictures on the skin (tools/art.py reads this): [wave][frame][128 points].
static void shapes() {
    FILE* f = std::fopen("build/waves.json", "w");
    check(f, "build/waves.json");
    const Rom& r = rom();
    std::fprintf(f, "[");
    for (int w = 0; w < NWAVES; w++) {
        std::fprintf(f, "%s\n[", w ? "," : "");
        for (int k = 0; k < NF; k++) {
            const int16_t* t = r.at(w, 7) + k * r.span[7];
            const int step = Rom::sizeOf(7) / 128;
            std::fprintf(f, "%s[", k ? "," : "");
            for (int i = 0; i < 128; i++) std::fprintf(f, "%s%.3f", i ? "," : "", t[i * step] / 32768.0f);
            std::fprintf(f, "]");
        }
        std::fprintf(f, "]");
    }
    std::fprintf(f, "\n]\n");
    std::fclose(f);
}

static void programs(bool wavs, int part, int parts) {
    FILE* levels = std::fopen(("build/levels_" + std::to_string(part) + ".txt").c_str(), "w");
    check(levels, "build/levels.txt");
    int count = plugin->numPrograms(), bad = 0;
    for (int index = part; index < count; index += parts) {
        fresh(index);
        std::string name = plugin->programName(index);
        bool mono = plugin->get(kvoices) < 1.5f;
        double eL = 0, eR = 0, tail = 0; float peak = 0;
        const int hold = int(3.0 * rate), total = int(5.0 * rate);
        record = wavs; tape.clear();
        for (int s = 0; s < total; s += 128) {
            if (s == 0 && mono) block(128, {E::noteOn(0, 36, 100)});
            else if (s == 0) block(128, {E::noteOn(0, 48, 100), E::noteOn(0, 55, 100), E::noteOn(0, 60, 100), E::noteOn(0, 64, 100)});
            else if (mono && s / 128 == hold / 256) block(128, {E::noteOn(0, 41, 100), E::noteOff(0, 36)});
            else if (s / 128 == hold / 128) block(128, {E::noteOff(0, 41), E::noteOff(0, 36), E::noteOff(0, 48), E::noteOff(0, 55), E::noteOff(0, 60), E::noteOff(0, 64)});
            else block(128);
            if (s < hold)
                for (int i = 0; i < 128; i++) {
                    eL += L[i] * L[i]; eR += R[i] * R[i];
                    peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
                }
        }
        if (wavs) { wav(("build/demo/" + name + ".wav").c_str()); }
        record = false;
        for (int s = 0; s < int(40 * rate); s += 512) block(512);
        for (int i = 0; i < 512; i++) tail = std::max(tail, double(std::fabs(L[i]) + std::fabs(R[i])));
        double rms = 10 * std::log10((eL + eR) / (2.0 * hold) + 1e-20), bal = 10 * std::log10((eL + 1e-20) / (eR + 1e-20));
        std::printf("%-18s RMS %6.1f dB  peak %5.2f  L-R %+4.1f dB  rest %.1e\n", name.c_str(), rms, peak, bal, tail);
        std::fprintf(levels, "LEVEL\t%s\t%.2f\t%.3f\t%.2f\n", name.c_str(), rms, peak, bal);
        if (!(rms > -45)) { std::printf("  ^ not audible\n"); bad++; }
        if (!(peak < 0.98f)) { std::printf("  ^ over full scale\n"); bad++; }
        if (!(std::fabs(bal) < 3.0)) { std::printf("  ^ not balanced left and right\n"); bad++; }
        if (!(tail < 2e-3)) { std::printf("  ^ not silent 40 s after release\n"); bad++; }
    }
    std::fclose(levels);
    check(bad == 0, "every program audible, under full scale, balanced, silent after release");
}

static void stress(int part) {
    uint32_t r = 22222 + 977u * uint32_t(part);
    auto rnd = [&] { r = r * 1664525u + 1013904223u; return (r >> 8) * (1.0f / 16777216.0f); };
    for (double sr : {part == 0 ? 44100.0 : part == 1 ? 48000.0 : 96000.0}) {
        rate = sr;
        fresh(0);
        int held[8] = {0};
        for (long s = 0; s < long(15 * sr);) {
            int n = 1 + int(rnd() * rnd() * 511);
            for (int k = 0; k < 6; k++) {
                int j = int(rnd() * kSound);
                const auto& d = plugin->param(j);
                setp(j, d.min + rnd() * (d.max - d.min));
            }
            if (rnd() < 0.02f) plugin->setProgram(int(rnd() * plugin->numPrograms()));
            if (rnd() < 0.004f) plugin->reset();
            if (rnd() < 0.01f) { playing = !playing; ppq = rnd() * 4000 - 8; }      // also a count-in (before zero) and far into a song
            if (rnd() < 0.01f) bpm = 30 + rnd() * 300;
            int slot = int(rnd() * 8), note = 12 + int(rnd() * 108);
            E bend = E::cc(0, 0, 0); bend.data[0] = 0xE0; bend.data[1] = uint8_t(rnd() * 127); bend.data[2] = uint8_t(rnd() * 127);
            E press = E::cc(0, 0, 0); press.data[0] = 0xD0; press.data[1] = uint8_t(rnd() * 127);
            if (rnd() < 0.5f) {
                if (held[slot]) block(n, {E::noteOff(0, held[slot])});
                else block(n, {E::noteOn(0, note, 1 + int(rnd() * 126), int(rnd() * n)), E::cc(0, 1, int(rnd() * 127)), E::cc(0, 64, rnd() < 0.3f ? 127 : 0), bend, press});
                held[slot] = held[slot] ? 0 : note;
            } else block(n);
            s += n;
        }
    }
    rate = 44100; bpm = 120; playing = false;
    std::printf("stress: random parameters, programs, resets, tempo, transport and notes, part %d (44.1 / 48 / 96 kHz) passed\n", part);
}

static void retrigger() {
    for (const char* name : {"First Glimmer", "Marble Run", "Undertow"}) {
        fresh(programCalled(name));
        float worst = 0, prev = 0, peak = 0;
        for (int hit = 0; hit < 12; hit++) {
            block(128, {E::noteOn(0, 45, 120)});
            for (int k = 0; k < 20; k++) {
                if (k) block(128);
                for (int i = 0; i < 128; i++) { worst = std::max(worst, std::fabs(L[i] - prev)); peak = std::max(peak, std::fabs(L[i])); prev = L[i]; }
            }
        }
        std::printf("played again (%s): largest step %.4f against a peak of %.3f\n", name, worst, peak);
        check(worst < 0.5f * peak + 0.02f, "notes played again do not pop");
    }
}


int main(int argc, char** argv) {
    const std::string part = argc > 1 ? argv[1] : "core";
    auto began = Stopwatch::now();
    rom();
    const double built = 1000 * std::chrono::duration<double>(Stopwatch::now() - began).count();
    plugin = new Glimmerz();
    if (part == "core") { std::printf("waves: %d frames took %.0f ms to build on this computer, %.1f MB\n", NWAVES * NF, built, rom().data.size() * 2 / 1048576.0); shapes(); pitch(); }
    if (part == "more") { filter(); sources(); keyModes(); display(); retrigger(); }
    if (part == "arps") arps();
    if (part == "stress") stress(std::atoi(argv[2]));
    if (part == "programs") programs(argc > 4, std::atoi(argv[2]), std::atoi(argv[3]));
    if (part == "speed") speed();
    return 0;
}
