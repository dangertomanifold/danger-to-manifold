#pragma once
#include <cmath>

namespace gt2::audio {

// The closed valve of a sports exhaust sends the engine's sound through the long way of the silencer: quieter, the top gone.
struct ExhaustValve {
    float z1 = 0, z2 = 0;
    static float Glide(float now, float target, double k) { const float to = now + float((target - now) * k); return std::abs(target - to) < .001f ? target : to; }
    static float Cut(float open, float rate) { return 1 - std::exp(-6.2832f * 650 * std::pow(24.f, open) / rate); } // 650 Hz closed, over 15 kHz open
    float operator()(float x, float open, float cut) { // two poles; `cut` from Cut()
        z1 += (x - z1) * cut, z2 += (z1 - z2) * cut;
        return open >= 1 ? x : z2 * (.55f + .45f * open) * (1 - open) + x * open;
    }
};

} // namespace gt2::audio
