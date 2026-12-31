#pragma once
// Ours: a worn gearbox going into gear (RaceSim::Grinds). Calculated, no recording. Steel teeth hammer past each other hundreds of times a
// second and every hit rings the shafts and the casing: many short, clashing notes between 400 and 3500 Hz. Few notes sound like a doorbell and
// noise alone hisses. At the end the gear falls in.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace gt2::audio {

inline constexpr int32_t kGrindVolume = 0x3800;

struct GrindKind { double from, to, scale, ring, beat, dirt; }; // teeth a second at the start and the end, the size of the steel (its pitch), how long it rings, how uneven the hits are, how torn it is
inline constexpr GrindKind kGrindKinds[] = {
    {560, 380, 1.3, 2.2, .7, 1.5}, // a small car's thin gears scream
    {300, 150, .74, 1.5, .9, 2.6}, // a big car's heavy ones hammer
};

inline constexpr int kBigGearsKg = 1200;

inline std::vector<float> GearGrind(const GrindKind& kind) { // 44100 Hz, FuelShotData takes it from there
    constexpr double kHz = 44100, kPi2 = 6.283185307179586, kLong = 0.42, kIn = 0.33; // kIn: the gear falls in
    constexpr int kNotes = 34;
    uint32_t dice = 0x6EA12B0Du;
    const auto random = [&] { return dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5, double(dice % 100001) / 100000; };
    struct Note { double c, s, keep, gain, re = 0, im = 0, wander = 1, to = 1; } notes[kNotes];
    for (int n = 0; n < kNotes; n++) {
        const double hz = 380 * std::pow(3900. / 380, (n + .8 * random()) / kNotes) * kind.scale, ring = kind.ring * .0065 * std::pow(900 / hz, .45) * (.6 + .8 * random());
        const double off = std::log2(hz / (1250 * kind.scale)); // loudest between 800 and 1600 Hz, as measured
        notes[n] = {std::cos(kPi2 * hz / kHz), std::sin(kPi2 * hz / kHz), std::exp(-1 / (ring * kHz)), std::exp(-off * off * .75) * (.5 + random())};
    }
    std::vector<float> out(size_t(kHz * kLong));
    double next = 0, top = 0, press = 1, pressTo = 1, before = 0;
    bool in = false;
    for (size_t i = 0; i < out.size(); i++) {
        const double t = double(i) / kHz;
        if (i % 700 == 0) { // the hand on the lever is not steady, and other parts ring each time
            pressTo = .45 + .75 * random();
            for (Note& n : notes) n.to = .25 + 1.3 * random();
        }
        press += (pressTo - press) * .004;
        double hit = 0;
        if (t < kIn && t >= next) {
            hit = press * (1 - kind.beat + 2 * kind.beat * random() * random());
            next = t + (.72 + .56 * random()) / (kind.from + (kind.to - kind.from) * t / kIn);
        }
        if (t >= kIn && !in) in = true, hit = 3.2;
        double v = 0;
        for (Note& n : notes) {
            n.wander += (n.to - n.wander) * .003;
            if (hit != 0) n.re += hit * n.gain * n.wander * (random() < .5 ? -1 : 1); // never the same blow twice
            const double re = (n.re * n.c - n.im * n.s) * n.keep;
            n.im = (n.re * n.s + n.im * n.c) * n.keep, n.re = re, v += n.im;
        }
        if (in) { const double s = t - kIn; v += 2.2 * std::exp(-s / .014) * std::sin(kPi2 * (170 * s - 420 * s * s)); }
        v = std::tanh(v * kind.dirt * .28);
        before += .55 * (v - before); // the casing keeps the edge in
        out[i] = float(before * std::min(t / .008, 1.0) * std::min((kLong - t) / .03, 1.0));
        top = std::max(top, std::abs(double(out[i])));
    }
    for (float& x : out) x = float(x * .9 / top);
    return out;
}

} // namespace gt2::audio
