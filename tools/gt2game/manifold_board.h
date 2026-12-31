#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "manifold_letters.h"

namespace gt2game {
// "Danger to Manifold", as on the laptop in the film's race: black letters on a sheet that changes its colour. The sheet and
// the letters' edge are white here and get the colour when drawn; the road stays visible through the sheet.
inline constexpr int kManifoldW = 512, kManifoldH = 240;
inline std::vector<uint32_t> ManifoldBoard() {
    constexpr int w = kManifoldW, h = kManifoldH;
    std::vector<int> ink;
    ink.reserve(size_t(w) * h);
    for (const uint16_t run : kManifoldLetters) ink.insert(ink.end(), run & 0xFFF, (run >> 12) * 17);
    ink.resize(size_t(w) * h);
    std::vector<uint32_t> out(size_t(w) * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int near = 0;
            for (int j = std::max(0, y - 2); j <= std::min(h - 1, y + 2); j++)
                for (int i = std::max(0, x - 2); i <= std::min(w - 1, x + 2); i++)
                    if ((i - x) * (i - x) + (j - y) * (j - y) <= 5) near = std::max(near, ink[size_t(j) * w + size_t(i)]);
            const int letter = ink[size_t(y) * w + size_t(x)], white = 255 - letter;
            const bool frame = x < 3 || y < 3 || x >= w - 3 || y >= h - 3;
            const int alpha = std::max({frame ? 200 : 64, near * 235 / 255, letter * 225 / 255});
            out[size_t(y) * w + size_t(x)] = uint32_t(alpha) << 24 | uint32_t(white) * 0x010101u;
        }
    return out;
}
// Yellow, orange, red and back.
inline std::array<uint8_t, 3> ManifoldColour(int step) {
    static constexpr std::array<uint8_t, 3> kColours[] = {{235, 225, 60}, {255, 140, 40}, {255, 70, 50}, {255, 140, 40}};
    return kColours[step / 12 % 4];
}
} // namespace gt2game
