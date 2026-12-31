#pragma once
// The colours of the mod's menus, in one place, and the painter that puts them on pictures drawn in the disc's orange.
// Blue is the main colour, red stands only for what matters most, graphite for the districts of the map. GT2_OLD_COLOURS=1 keeps the orange.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <utility>
#include <vector>
namespace gt2::ui {
struct Colour { int r, g, b; };
inline constexpr Colour kMain{78, 156, 255}, kKey{236, 42, 48}, kPlain{128, 136, 150}, kBack{9, 10, 16};
inline constexpr Colour kMainDark{30, 62, 108};  // the lines of what is not chosen
inline constexpr Colour kMainDeep{14, 32, 60};   // the ground of what is
constexpr uint32_t Abgr(Colour c) { return uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16 | 0xFF000000u; }

inline bool Old() {
    static const bool old = [] { const char* v = std::getenv("GT2_OLD_COLOURS"); return v && *v == '1'; }();
    return old;
}

enum class Picture {
    kDrawn, // all of it is a drawing (the maps of the cities, the shop's signs over grey photographs)
    kMap,   // the main map: its deep orange signs are the districts
    kPhoto  // a photograph with signs on it: only the signs, found by their bright orange, change
};

struct Hue { float h, s, v; }; // h in degrees, below 0 for the reds next to violet
inline Hue HueOf(uint32_t c) {
    const float r = float(c & 255), g = float(c >> 8 & 255), b = float(c >> 16 & 255), v = std::max({r, g, b}), d = v - std::min({r, g, b});
    if (d <= 0) return {0, 0, v / 255};
    float h = v == r ? (g - b) / d : v == g ? (b - r) / d + 2 : (r - g) / d + 4;
    h *= 60;
    return {h > 300 ? h - 360 : h, d / v, v / 255};
}
// `c` as `to`: as light and as strong as it was, its alpha kept.
inline uint32_t Toned(uint32_t c, const Hue& from, Colour to) {
    const float light = std::min(1.f, from.v * 1.04f), s = std::min(1.f, from.s * 1.08f);
    const auto mix = [&](int k) { return uint32_t(std::lround(light * ((1 - s) * 245 + s * float(k)))); };
    return (c & 0xFF000000u) | mix(to.r) | mix(to.g) << 8 | mix(to.b) << 16;
}

inline void PaintAll(std::vector<uint32_t>& px, int width, int height, Picture kind) {
    const size_t n = size_t(width) * size_t(height);
    const auto target = [&](const Hue& h) -> const Colour* { // what the drawings' colours become
        if (h.h >= 27 && h.h < 50) return &kMain;
        if (h.h >= 6 && h.h < 27) return kind == Picture::kMap ? &kPlain : &kKey;
        return nullptr;
    };
    if (kind != Picture::kPhoto) {
        for (size_t i = 0; i < n; i++)
            if (const Hue h = HueOf(px[i]); h.s > .28f && h.v > .04f)
                if (const Colour* to = target(h)) px[i] = Toned(px[i], h, *to);
        return;
    }
    // The signs' bright orange, then the soft edge around it.
    std::vector<uint8_t> mark(n);
    std::vector<uint32_t> ring, next;
    for (size_t i = 0; i < n; i++)
        if (const Hue h = HueOf(px[i]); h.s > .7f && h.v > .8f) {
            if (h.h >= 30 && h.h < 45) mark[i] = 1;
            else if (h.h >= 11 && h.h < 22) mark[i] = 2;
            if (mark[i]) ring.push_back(uint32_t(i));
        }
    for (int step = 0; step < 5 && !ring.empty(); step++, ring.swap(next)) {
        next.clear();
        for (const uint32_t i : ring) {
            const int x = int(i % uint32_t(width)), y = int(i / uint32_t(width));
            for (const auto& [dx, dy] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
                if (x + dx < 0 || x + dx >= width || y + dy < 0 || y + dy >= height) continue;
                const size_t at = size_t(y + dy) * size_t(width) + size_t(x + dx);
                if (mark[at]) continue;
                if (const Hue h = HueOf(px[at]); h.s > .15f && h.v > .03f && h.h >= -5 && h.h < 48) mark[at] = mark[i], next.push_back(uint32_t(at));
            }
        }
    }
    for (size_t i = 0; i < n; i++)
        if (mark[i]) px[i] = Toned(px[i], HueOf(px[i]), mark[i] == 1 ? kMain : kKey);
}
struct Region { int x0, y0, x1, y1; bool drawn; }; // not touched, or (`drawn`) all of its orange changed
inline void Paint(std::vector<uint32_t>& px, int width, int height, Picture kind, std::span<const Region> regions = {}) {
    if (Old()) return;
    std::vector<std::vector<uint32_t>> kept;
    const auto each = [&](const Region& r, const auto& f) {
        for (int y = std::max(0, r.y0); y < std::min(height, r.y1); y++)
            for (int x = std::max(0, r.x0); x < std::min(width, r.x1); x++) f(px[size_t(y) * size_t(width) + size_t(x)]);
    };
    for (const Region& r : regions) kept.emplace_back(), each(r, [&](uint32_t& c) { kept.back().push_back(c); });
    PaintAll(px, width, height, kind);
    size_t at = 0;
    for (const Region& r : regions) {
        size_t i = 0;
        const auto& was = kept[at++];
        each(r, [&](uint32_t& c) {
            c = was[i++];
            if (const Hue h = HueOf(c); r.drawn && h.s > .5f && h.h >= 15 && h.h < 50) c = Toned(c, h, kMain);
        });
    }
}
} // namespace gt2::ui
