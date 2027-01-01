#pragma once
// A car in a colour its maker never gave it (gt2formats/special_paint.h). What the paint covers, and how its light and shade
// lie on it, is learnt from the car's own factory paints: every colour of its pictures is taken as `gain` times the paint plus
// `shine`, and the two are fitted over several of the paints. What the paints share (glass, rubber, lamps), or what does not follow
// the body's colour (a second colour, a badge), stays as it is.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gt2view::repaint {
using Rgb = std::array<float, 3>; // 0..1
constexpr size_t kMostPaints = 4;
struct Fit { bool painted = false; float gain = 1, shine = 0; };

inline Rgb Colour(uint32_t rgb) { return {float(rgb & 255) / 255, float(rgb >> 8 & 255) / 255, float(rgb >> 16 & 255) / 255}; }
// The shine of a body is white: it lightens a grey more than it does a colour, a middle grey the most, and a flat one would pass
// for silver. `by`: how much a middle grey is darkened for it.
inline Rgb Deeper(Rgb c, float by) {
    const float high = std::max({c[0], c[1], c[2]}), low = std::min({c[0], c[1], c[2]}), light = (high + low) / 2;
    const float k = 1 - by * std::max(0.f, 1 - 2 * (high - low)) * 4 * light * (1 - light);
    for (float& v : c) v *= k;
    return c;
}
inline float Distance(const Rgb& a, const Rgb& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

// One place of a picture under each of the paints, against the body's colour under the same paints.
inline Fit Learn(std::span<const Rgb> seen, std::span<const Rgb> body) {
    Fit fit;
    float change = 0;
    for (const Rgb& c : seen) for (size_t k = 0; k < 3; k++) change = std::max(change, std::abs(c[k] - seen[0][k]));
    if (change < .024f) return fit;
    const float n = float(seen.size() * 3);
    float x = 0, y = 0, xx = 0, xy = 0, yy = 0;
    for (size_t p = 0; p < seen.size(); p++) for (size_t k = 0; k < 3; k++) {
        const float a = body[p][k], b = seen[p][k];
        x += a, y += b, xx += a * a, xy += a * b, yy += b * b;
    }
    const float across = xx - x * x / n, along = xy - x * y / n, all = yy - y * y / n;
    if (across < 1e-5f) return fit;
    const float gain = along / across, left = std::max(0.f, all - gain * along);
    // Not the body's colour: it goes the other way, or most of its change is its own.
    if (gain <= .02f || (left > .45f * all && std::sqrt(left / n) > .05f)) return fit;
    fit.painted = true, fit.gain = std::min(gain, 2.5f), fit.shine = std::clamp((y - fit.gain * x) / n, -.35f, .8f);
    return fit;
}
inline Rgb Paint(const Fit& fit, const Rgb& body) {
    Rgb out;
    for (size_t k = 0; k < 3; k++) out[k] = std::clamp(fit.gain * body[k] + fit.shine, 0.f, 1.f);
    return out;
}
// The paints to learn from: the lightest, then always the one least like those already taken.
inline std::vector<size_t> Teachers(std::span<const Rgb> paints) {
    std::vector<size_t> out;
    if (paints.empty()) return out;
    const auto light = [](const Rgb& c) { return c[0] + c[1] + c[2]; };
    out.push_back(size_t(std::max_element(paints.begin(), paints.end(), [&](const Rgb& a, const Rgb& b) { return light(a) < light(b); }) - paints.begin()));
    while (out.size() < std::min(kMostPaints, paints.size())) {
        size_t best = 0;
        float far = .04f;
        bool found = false;
        for (size_t i = 0; i < paints.size(); i++) {
            float near = 9;
            for (const size_t t : out) near = std::min(near, Distance(paints[i], paints[t]));
            if (near > far) far = near, best = i, found = true;
        }
        if (!found) break;
        out.push_back(best);
    }
    return out;
}
inline size_t Nearest(std::span<const Rgb> paints, const Rgb& to) {
    return size_t(std::min_element(paints.begin(), paints.end(), [&](const Rgb& a, const Rgb& b) { return Distance(a, to) < Distance(b, to); }) - paints.begin());
}
} // namespace gt2view::repaint
