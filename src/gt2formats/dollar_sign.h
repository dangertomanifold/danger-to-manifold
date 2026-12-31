#pragma once
// Ours: money is in dollars. The disc's pages and our pictures have a coin with "Cr" drawn in them; the letters are painted over
// with the coin's own colour and a "$" is put there.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gt2::dollar {
#include "gt2formats/dollar_mask.inc"

// How much of the sign covers the square of `size` around (x, y): a sign `height` tall around (0, 0), leaning by `slant`.
inline double Ink(double x, double y, double size, double height, double slant) {
    constexpr int kFine = 4;
    const double scale = kMaskH / height;
    double sum = 0;
    for (int j = 0; j < kFine; j++)
        for (int i = 0; i < kFine; i++) {
            const double dy = y + ((j + .5) / kFine - .5) * size, dx = x + ((i + .5) / kFine - .5) * size + dy * slant;
            const int u = int(std::floor(dx * scale + kMaskW / 2.0)), v = int(std::floor(dy * scale + kMaskH / 2.0));
            if (u >= 0 && u < kMaskW && v >= 0 && v < kMaskH) sum += kMask[v * kMaskW + u];
        }
    return sum / (255.0 * kFine * kFine);
}

struct Coin { // on a page of the disc, in its pixels
    double x, y, rx, ry;
    uint32_t fill, ink; // 0xBBGGRR
    double height;      // of the sign
};
} // namespace gt2::dollar
