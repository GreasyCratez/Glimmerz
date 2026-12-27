// Shared parts of the engine: small maths, the filter's soft knee and the zero-delay four-pole ladder. The GreasyCratez family's own code (MIT). No allocation outside the
// constructor, no locks, files or logging.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace gz {
constexpr int TICK = 32;
constexpr float kPi = 3.14159265358979f, kTwoPi = 6.28318530717959f;
inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; } // NaN comes out as hi
inline float sat(float x) { return clampf(x, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + t * (b - a); }
inline float softClip(float x) {
    x = clampf(x, -1.5f, 1.5f);
    return x - (4.0f / 27.0f) * x * x * x; // reaches 1.0 at 1.5, slope 1 at 0
}
inline float fastSin(float phase01) { // sin(2 pi phase), parabolic, within about 0.1 %
    float x = phase01 - std::floor(phase01);
    x = 2.0f * x - 1.0f;
    float y = 4.0f * x * (1.0f - std::fabs(x));
    return -(0.225f * (y * std::fabs(y) - y) + y);
}
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float hashBi(uint32_t x) { return float(hash32(x) >> 8) * (2.0f / 16777216.0f) - 1.0f; }   // -1..1
// The filter's input stage: a straight line up to half scale, so a wave at its normal level goes through untouched
// (no new harmonics, so none that could fold back), then a soft knee that levels off at 1. Resonance and Drive push
// the signal into the knee; that is where the filter's growl and its limit come from.
inline float knee(float x) {
    float e = std::fabs(x) - 0.5f;
    if (e <= 0) return x;
    float t = clampf(2 * e, 0.0f, 1.5f);
    return std::copysign(0.5f + 0.5f * (t - (4.0f / 27.0f) * t * t * t), x);
}

// Four one-pole stages in a loop, solved with no delay in the feedback (trapezoidal), the loop's input going through
// knee(). Low 24 is the fourth stage, Low 12 the second; Band (12 dB an octave each side) and High (12 dB) are sums
// of the stages.
struct Ladder {
    float s[4] = {0, 0, 0, 0};
    void clear() { s[0] = s[1] = s[2] = s[3] = 0; }
    inline float run(float x, float G, float k, int type) {
        float G2 = G * G, b = 1 - G;
        float S = (G2 * G * s[0] + G2 * s[1] + G * s[2] + s[3]) * b;
        float u = knee((x * (1 + 0.3f * k) - k * S) / (1 + k * G2 * G2));
        float v = (u - s[0]) * G, y1 = v + s[0]; s[0] = y1 + v;
        v = (y1 - s[1]) * G; float y2 = v + s[1]; s[1] = y2 + v;
        v = (y2 - s[2]) * G; float y3 = v + s[2]; s[2] = y3 + v;
        v = (y3 - s[3]) * G; float y4 = v + s[3]; s[3] = y4 + v;
        switch (type) {
        case 0: return y4;
        case 1: return y2;
        case 2: return 4 * (y2 - 2 * y3 + y4);
        default: return u - 2 * y1 + y2;
        }
    }
};

} // namespace gz
