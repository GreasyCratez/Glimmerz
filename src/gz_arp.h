// Glimmerz arpeggiator: 32 patterns (our own). It runs on the audio thread, once every 32 samples, from fixed-size arrays.
// The first eight are rules (up, down ...); the others are rows of sixteen steps written as text:
//   note row   . rest   0-7 a held note, counted from the lowest (past the last one it starts again an octave up)
//              c all held notes   r any held note   - the note before rings on
//   push row   1-9 how hard      scan row   0-9 where the frames go (5: nowhere), times Arp Scan      pan row   0-9, 5 is the middle
#pragma once
#include "gz_core.h"
namespace gz {
struct Pattern { const char *note, *push, *scan, *pan; };
constexpr int kRules = 8, kPatterns = 32;
static const Pattern kRows[kPatterns - kRules] = {
    {"0.0.0.0.0.0.0.0.", "9.5.7.5.8.5.7.6.", "5555555555555555", "5555555555555555"},       // Root Pulse
    {"0.012.120.012.21", "9.579.579.579.56", "5.468.468.468.46", "5555555555555555"},       // Gallop
    {"02.13.24.02.31.2", "95.75.85.95.75.6", "57.57.57.57.57.5", "3737373737373737"},       // Skip Rope
    {"..c...c...c...c.", "..9...7...8...7.", "5555555555555555", "5555555555555555"},       // Offbeat
    {"0..1..2.0..1..2.", "9..7..8.9..7..6.", "3..5..8.3..5..8.", "5..3..7.5..3..7."},       // Three Two
    {"0-1.0-2.0-3.0-2.", "9-6.8-6.8-7.8-6.", "5-7.5-7.5-8.5-7.", "5555555555555555"},       // Bounce
    {"0102030401020304", "9565758595657585", "2435465768798675", "5555555555555555"},       // Ladder
    {"0.0.....0.0..1..", "9.6.....9.6..5..", "5.5.....5.5..8..", "5555555555555555"},       // Heartbeat
    {"000.111.222.111.", "975.975.975.975.", "579.579.579.579.", "4446444644464446"},       // Stutter
    {"0123012301230123", "9222922292229223", "5555555555555555", "5284528452845284"},       // Ghost Notes
    {"0.4.1.5.2.6.1.5.", "9.6.8.6.8.6.7.6.", "3.7.3.7.3.7.3.7.", "3.7.3.7.3.7.3.7."},       // Octave Hop
    {"0.2.0.2.1.3.1.3.", "9.6.7.6.8.6.7.6.", "5555555555555555", "3.7.3.7.3.7.3.7."},       // Fifth Hop
    {"0.0.0-.1-.1-.0.0", "9.7.8-.8-.8-.6.6", "5.5.8-.8-.8-.5.5", "5555555555555555"},       // Morse
    {"0213.2041.32.140", "9657.6857.66.758", "3857.2946.75.386", "2846.7352.64.837"},       // Broken
    {"01.12.23.34.45.6", "95.75.85.75.85.6", "12.34.45.56.78.9", "5555555555555555"},       // Climb
    {"65.54.43.32.21.0", "95.75.85.75.85.6", "98.76.65.54.32.1", "5555555555555555"},       // Fall
    {"0000000011111111", "9555755595557555", "0123456789987654", "5555555555555555"},       // Scan Up
    {"c---c---c---c---", "9---7---8---7---", "0246864202468642", "5555555555555555"},       // Scan Wave
    {"0123321001233210", "9656956596569565", "5555555555555555", "0123456789876543"},       // Pan March
    {"cc.cc.c.cc.cc.cc", "96.96.9.96.96.97", "57.57.5.57.57.58", "5555555555555555"},       // Trance Gate
    {"3210.3210.3210.0", "9765.9765.9765.8", "8642.8642.8642.5", "7643.7643.7643.5"},       // Tumble
    {"012345543210012.", "956565956565956.", "345678876543345.", "5555555555555555"},       // Sixes
    {"r..r.r..rr..r..r", "7..5.8..64..9..5", "2..8.5..37..9..1", "1..8.3..69..2..7"},       // Raindrops
    {"0---1.2---3.0-1.", "9---5.8---5.7-5.", "5---8.5---8.5-8.", "5---2.5---8.5-5."},       // Long Short
};
struct Arp {
    static constexpr int kKeys = 16, kOut = 24;
    int key[kKeys] = {0}, vel[kKeys] = {0}, ch[kKeys] = {0}, n = 0, downs = 0;       // in the order they were played
    long long lastStep = -1;
    double pos = 0;                                // in steps, when the song is not running
    int count = 0;
    uint32_t rng = 7;
    struct Out { bool on = false; int voice = 0; unsigned stamp = 0; float left = 0; } out[kOut];
    float rnd() { rng = rng * 1664525u + 1013904223u; return float(rng >> 8) * (1.0f / 16777216.0f); }
    void clear() { n = downs = 0; lastStep = -1; pos = 0; count = 0; for (auto& o : out) o = Out{}; }
    void press(int k, int v, int c, bool hold) {
        if (hold && downs == 0) n = 0;             // Hold: a new hand replaces the chord
        downs++;
        for (int i = 0; i < n; i++) if (key[i] == k) return;
        if (n < kKeys) { if (n == 0) { count = 0; lastStep = -1; pos = 0; } key[n] = k; vel[n] = v; ch[n++] = c; }
    }
    void release(int k, bool hold) {
        downs = std::max(0, downs - 1);
        if (!hold) drop(k);
    }
    void drop(int k) {
        for (int i = 0; i < n; i++)
            if (key[i] == k) { for (int j = i; j + 1 < n; j++) { key[j] = key[j + 1]; vel[j] = vel[j + 1]; ch[j] = ch[j + 1]; } n--; return; }
    }
    int sorted(int* s) const {
        for (int i = 0; i < n; i++) { int j = i; for (; j > 0 && s[j - 1] > key[i]; j--) s[j] = s[j - 1]; s[j] = key[i]; }
        return n;
    }
};
} // namespace gz
