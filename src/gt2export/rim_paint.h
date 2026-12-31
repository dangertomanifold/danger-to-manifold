#pragma once
// Painted wheels of the expansion. The paint is kept in the car's wheel word (CarConfig +0x00), in bits no wheel uses: a fitted rim's
// word is 0x9 (fitted_rims.h) and its low bits are free; a car on its own wheels, whose word is 0, gets 0xA with nothing but the paint.
// Bits 0..7 and 10..12: ten of colour, one of finish. Bits 8..9 stay the dish code. All zero = as the wheel was made.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gt2export/fitted_rims.h"

namespace gt2::rims {
struct PaintColour { const char* name; uint32_t rgb; }; // red lowest
constexpr uint32_t PaintRgb(uint32_t hex) { return hex >> 16 | (hex & 0xFF00) | (hex & 0xFF) << 16; }
// Saved by number: the order stays. Behind them a cube of ten steps a side, for a car's own colour.
constexpr std::array<PaintColour, 23> kPaints{{{"Silver", PaintRgb(0xAEB2B7)}, {"White", PaintRgb(0xF2F2EE)}, {"Black", PaintRgb(0x1A1A1D)}, {"Graphite", PaintRgb(0x44484E)},
    {"Gunmetal", PaintRgb(0x6A6E76)}, {"Gold", PaintRgb(0xCB9A34)}, {"Champagne", PaintRgb(0xCDB88E)}, {"Bronze", PaintRgb(0x8C6034)},
    {"Dark bronze", PaintRgb(0x56402B)}, {"Copper", PaintRgb(0xB0602F)}, {"Red", PaintRgb(0xC01A1C)}, {"Burgundy", PaintRgb(0x661424)},
    {"Orange", PaintRgb(0xE8660F)}, {"Yellow", PaintRgb(0xF2C40E)}, {"Lime", PaintRgb(0x94CC22)}, {"Green", PaintRgb(0x1D8038)},
    {"Racing green", PaintRgb(0x15482E)}, {"Turquoise", PaintRgb(0x1FA3A0)}, {"Sky blue", PaintRgb(0x62AEDE)}, {"Blue", PaintRgb(0x1B4FB8)},
    {"Navy", PaintRgb(0x1A2C58)}, {"Purple", PaintRgb(0x64309A)}, {"Pink", PaintRgb(0xE4609C)}}};
constexpr uint32_t kPaintBits = 0x1CFF, kMatte = 0x1000, kFirstMixed = uint32_t(kPaints.size()) + 1;
constexpr int kPaintSteps = 10;

constexpr uint32_t Unpainted(uint32_t word) { return word >> 28 == 0xA ? 0 : Ours(word) ? word & ~kPaintBits : word; }
constexpr bool Paintable(uint32_t word) { return Ours(word) || (Unpainted(word) & 0xFFFFE0FFu) == 0; }
constexpr uint32_t PaintOf(uint32_t word) { return Ours(word) || word >> 28 == 0xA ? word & kPaintBits : 0; } // 0 = none
// `paint` = PaintOf's: a colour with or without kMatte. `word` = the wheels, painted or not; their dish code stays.
constexpr uint32_t WithPaint(uint32_t word, uint32_t paint) {
    if (!Paintable(word)) return word;
    if (!(paint & ~kMatte)) return Unpainted(word);
    return (Ours(word) ? word & ~kPaintBits : 0xA0000000u | (word & 0x300)) | (paint & kPaintBits);
}
constexpr bool Dressed(uint32_t word) { return Ours(word) || PaintOf(word); } // the expansion draws something on these wheels
constexpr uint32_t PaintNumber(uint32_t paint) { return (paint & 0xFF) | (paint >> 2 & 0x300); } // 1.. = kPaints, kFirstMixed.. = the cube
constexpr uint32_t PaintCode(uint32_t number, bool matte) { return (number & 0xFF) | (number & 0x300) << 2 | (matte && number ? kMatte : 0); }

inline int PaintStep(int i) { return int(std::lround(255 * std::pow(i / double(kPaintSteps - 1), 1.4))); } // finer in the dark
inline uint32_t PaintNear(uint32_t rgb) { // the number of the mixed colour closest to it
    uint32_t number = 0;
    for (int c = 0; c < 3; c++) {
        int best = 0;
        for (int i = 1; i < kPaintSteps; i++)
            if (std::abs(PaintStep(i) - int(rgb >> c * 8 & 255)) < std::abs(PaintStep(best) - int(rgb >> c * 8 & 255))) best = i;
        number = number * kPaintSteps + uint32_t(best);
    }
    return kFirstMixed + number;
}
inline uint32_t PaintColourOf(uint32_t paint) {
    const uint32_t number = PaintNumber(paint);
    if (!number) return 0;
    if (number < kFirstMixed) return kPaints[number - 1].rgb;
    const int n = int(number - kFirstMixed);
    return uint32_t(PaintStep(n / 100 % 10)) | uint32_t(PaintStep(n / 10 % 10)) << 8 | uint32_t(PaintStep(n % 10)) << 16;
}

// Paints the picture of a wheel, colour by colour. The wheel's own light and shade is kept: `metal` = how bright its bare face is.
class Painter {
public:
    Painter(uint32_t paint, float metal) : matte_((paint & kMatte) != 0), metal_(std::max(metal, .06f)) {
        const uint32_t rgb = PaintColourOf(paint);
        for (int c = 0; c < 3; c++) colour_[c] = float(rgb >> c * 8 & 255) / 255;
    }
    static float Light(float r, float g, float b) { return std::max(.3f * r + .59f * g + .11f * b, .75f * std::max({r, g, b})); }
    // r, g, b 0..1
    std::array<float, 3> operator()(std::array<float, 3> in) const {
        const float l = Light(in[0], in[1], in[2]) / metal_;
        const float body = matte_ ? std::min(1.f, .16f + .84f * std::pow(std::min(l, 1.f), .8f)) * std::min(1.f, l * 3) : std::min(l, 1.12f);
        const float shine = matte_ ? 0.f : std::clamp((l - .9f) * .5f, 0.f, .38f); // the lamp's reflection in the lacquer
        std::array<float, 3> out;
        for (size_t c = 0; c < 3; c++) out[c] = std::min(1.f, colour_[c] * body * (matte_ ? .9f : 1.f) * (1 - shine) + shine);
        return out;
    }

private:
    bool matte_;
    float metal_, colour_[3]{};
};
// How bright the face is: `share` of the weighted samples (light, weight) are darker.
inline float Metal(std::vector<std::array<float, 2>>& samples, float share) {
    std::sort(samples.begin(), samples.end());
    float all = 0, sum = 0;
    for (const auto& s : samples) all += s[1];
    for (const auto& s : samples) if ((sum += s[1]) >= all * share) return s[0];
    return .7f;
}

// A 3D rim in the paint of its wheel word. Its badges (small pictures of their own) stay.
inline void Paint(Rim& r, uint32_t paint) {
    if (!(paint & ~kMatte)) return;
    const auto part = [](uint32_t q, int c) { return float(q >> c * 8 & 255) / 255; };
    std::vector<std::array<float, 2>> seen; // the face as it is seen from outside
    for (size_t t = 0; t + 3 <= r.vertices.size(); t += 3) {
        const auto* v = &r.vertices[t];
        const auto& image = r.images[v->image];
        if (image.width < 128) continue;
        const float area = std::abs((v[1].z - v[0].z) * (v[2].y - v[0].y) - (v[2].z - v[0].z) * (v[1].y - v[0].y));
        for (int k = 0; k < 4; k++) {
            const float a = k == 1 ? .6f : k ? .2f : .3334f, b = k == 2 ? .6f : k ? .2f : .3333f, c = 1 - a - b;
            const auto at = [](float x, uint32_t size) { const int i = int(std::floor(x * float(size))) % int(size); return uint32_t(i < 0 ? i + int(size) : i); };
            const uint32_t q = r.texels[image.first + at(a * v[0].v + b * v[1].v + c * v[2].v, image.height) * image.width + at(a * v[0].u + b * v[1].u + c * v[2].u, image.width)];
            if (q >> 24 >= 128) seen.push_back({Painter::Light(part(q, 0), part(q, 1), part(q, 2)), area});
        }
    }
    const Painter painter(paint, Metal(seen, .62f));
    for (const auto& image : r.images)
        if (image.width >= 128)
            for (uint32_t i = 0; i < image.width * image.height; i++) {
                uint32_t& q = r.texels[image.first + i];
                const auto out = painter({part(q, 0), part(q, 1), part(q, 2)});
                q = (q & 0xFF000000u) | uint32_t(out[0] * 255 + .5f) | uint32_t(out[1] * 255 + .5f) << 8 | uint32_t(out[2] * 255 + .5f) << 16;
            }
}
} // namespace gt2::rims
