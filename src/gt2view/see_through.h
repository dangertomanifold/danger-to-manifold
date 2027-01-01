#pragma once
// What appears on the display while driving lets the road through a little: the plate, its border and its shadow. Its words stay solid.
// One number for all of it: the notes of the race (race_words.h), the notices, the D-pad's window, the achievements, the film lines.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace gt2view {
constexpr double kSeeThrough = .76; // what is left of the plate

inline uint32_t Faded(uint32_t p, double by) { return (p & 0xFFFFFF) | uint32_t(std::lround(double(p >> 24) * by)) << 24; }
inline void SeeThrough(std::vector<uint32_t>& px) { // all that is drawn so far
    for (uint32_t& p : px) p = Faded(p, kSeeThrough);
}
// A texel of a finished picture where its plate alone would be `plate`: the further from it, the more of it is a letter.
inline uint32_t SeeThrough(uint32_t p, uint32_t plate) {
    int away = 0;
    for (int s = 0; s < 24; s += 8) away = std::max(away, std::abs(int(p >> s & 255) - int(plate >> s & 255)));
    return Faded(p, kSeeThrough + (1 - kSeeThrough) * std::min(1., away / 96.));
}
} // namespace gt2view
