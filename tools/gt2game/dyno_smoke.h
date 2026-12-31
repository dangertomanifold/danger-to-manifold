#pragma once
// The exhaust smoke in the dyno's test cell: the race's rules (gt2formats/exhaust_smoke.h) and puffs of the
// same kind (gt2view/smoke.h), painted into the page. The camera looks at the front of the car, so the smoke is behind it.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "dyno_page.h"
#include "gt2formats/exhaust_smoke.h"
#include "gt2view/smoke.h"

namespace gt2game {

class DynoSmoke {
public:
    // One 30 Hz step of the engine on the rollers; `load` 0..1.
    void Step(const gt2::dyno::Parts& parts, const gt2::dyno::Map& map, const gt2::wear::Wear& wear, double rpm, int revLimit, double load) {
        for (Blob& p : puffs_) {
            if (p.life <= 0) continue;
            if ((p.age += 1.f / 30) >= p.life) { p.life = 0; continue; }
            p.back += p.speed / 30, p.speed *= .93f, p.side += p.drift / 30;
            p.up = std::min(3.f, p.up + p.rise / 30);
            const float pull = std::min(.06f, .022f * p.age); // the extractor fan in the side wall takes it, over the back of the car
            p.side += (kFan[0] - p.side) * pull, p.up += (kFan[1] - p.up) * pull * .6f, p.back += (kFan[2] - p.back) * pull;
        }
        const float afr = parts.diesel && rpm > 1000 ? float(gt2::dyno::Read(parts, gt2::dyno::WithoutSmoke(map), rpm, 1).afr) : 0;
        exhaust_.Step(wear, parts.Turbo(), parts.diesel, float(load), float(rpm / std::max(1, revLimit)), afr, map.smoke);
        const float revs = float(rpm / std::max(1, revLimit));
        Blow(exhaust_.soot, true, revs), Blow(exhaust_.oil, false, revs);
    }
    void Puff(float size) { exhaust_.Puff(size); }
    bool Any() const { return std::any_of(puffs_.begin(), puffs_.end(), [](const auto& p) { return p.life > 0; }); }
    float Soot() const { return exhaust_.soot; }

    // Into the page's test cell; `tail` = the car's rear end, metres from its origin.
    void Paint(std::vector<uint32_t>& page, int width, double tail) const;

private:
    static constexpr float kFan[3] = {3.5f, 2.f, -1.8f}; // across, up, from the tail
    struct Blob {
        float age = 0, life = 0, back = 0, side = 0, up = 0, speed = 0, drift = 0, rise = 0, size = 0, alpha = 0;
        int picture = 0;
        bool black = false;
    };
    void Blow(float amount, bool black, float revs) {
        if (amount <= .02f) return;
        float& carry = carry_[black];
        carry += amount * .9f;
        for (; carry >= 1; carry -= 1) {
            Blob& p = puffs_[next_];
            next_ = (next_ + 1) % puffs_.size();
            p = {};
            p.life = (2.2f + 1.5f * amount) * (.8f + .4f * Random()), p.side = -.48f, p.up = .25f;
            p.speed = (1.f + 1.6f * revs) * (.8f + .4f * Random()), p.drift = (Random() - .4f) * 1.1f, p.rise = .45f + .9f * Random();
            p.size = .4f + .55f * amount, p.alpha = (black ? 1.f : .5f) * std::min(.8f, .12f + .5f * amount), p.picture = int(Random() * 16), p.black = black;
        }
    }
    float Random() {
        seed_ ^= seed_ << 13, seed_ ^= seed_ >> 17, seed_ ^= seed_ << 5;
        return float(seed_ & 0xFFFFFF) / 16777216.f;
    }
    gt2::ExhaustSmoke exhaust_;
    std::array<Blob, 170> puffs_{};
    std::array<float, 2> carry_{};
    size_t next_ = 0;
    uint32_t seed_ = 0x2F6E2B1;
};

inline void DynoSmoke::Paint(std::vector<uint32_t>& page, int width, double tail) const {
    using V = DynoVisit;
    if (!Any()) return;
    static const std::vector<uint32_t> pictures = gt2view::SmokeCloud::Textures();
    constexpr int kSize = gt2view::SmokeCloud::kTexture, kW = V::kCarW / 2 + 2, kH = V::kCarH / 2 + 2; // half the page's resolution is plenty
    static std::vector<float> clear, light; // what is left of the room behind the smoke, and the smoke's own light
    clear.assign(size_t(kW) * kH, 1.f), light.assign(size_t(kW) * kH, 0.f);
    static const auto view = gt2::menu::MenuCarLinear(DynoView(1, 1));
    const auto place = [&](double x, double y, double z) { // the cell's picture, at half size
        double a[3];
        for (int r = 0; r < 3; r++) a[r] = double(view.rows[r][0]) * x + double(view.rows[r][1]) * y + double(view.rows[r][2]) * z + double(view.rows[r][3]);
        const double k = double(view.H) / std::max(.1, a[2]);
        return std::array<double, 3>{((double(view.originX) + k * a[0]) * 15 / 8 + 160 - V::kCarX) / 2, ((double(view.originY) + k * a[1]) * 3 / 2 - V::kCarY) / 2, k * 15 / 16};
    };
    std::vector<std::pair<double, const Blob*>> order;
    for (const Blob& p : puffs_) if (p.life > 0) order.push_back({place(p.side, p.up, tail + p.back)[2], &p});
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; }); // the farthest first
    // The strips on the walls light the soot from above: the room behind it is nearly as dark as the smoke.
    const auto soot = [](uint32_t texel, float down) { return std::clamp((float(texel & 255) - 170) * .7f, 0.f, 60.f) * (1.1f - .9f * down) + 5; };
    for (const auto& [scale, puff] : order) {
        const Blob& p = *puff;
        const double t = p.age / p.life, half = (.07 + (p.size - .07) * (1 - std::exp(-2.8 * t)) / .939) * scale;
        const float alpha = p.alpha * float(std::min(1.0, p.age / .07) * std::pow(1 - t, 1.2));
        if (alpha < .004f || half < 1) continue;
        const auto at = place(p.side, std::max<double>(p.up, half / scale * .7), tail + p.back);
        const uint32_t* picture = pictures.data() + size_t(p.picture & 3) * kSize * kSize;
        const int x0 = std::max(0, int(at[0] - half)), x1 = std::min(kW - 1, int(at[0] + half)), y0 = std::max(0, int(at[1] - half)), y1 = std::min(kH - 1, int(at[1] + half));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                int u = std::clamp(int((x - at[0] + half) / (2 * half) * kSize), 0, kSize - 1), v = std::clamp(int((y - at[1] + half) / (2 * half) * kSize), 0, kSize - 1);
                if (p.picture & 4) u = kSize - 1 - u;
                if (p.picture & 8) v = kSize - 1 - v;
                const uint32_t texel = picture[v * kSize + u];
                const float a = alpha * float(texel >> 24) / 255.f, shade = p.black ? soot(texel, float(v) / kSize) : float(texel & 255) * .62f * float(1.15 - .3 * v / kSize);
                const size_t i = size_t(y) * size_t(kW) + size_t(x);
                clear[i] *= 1 - a, light[i] = light[i] * (1 - a) + shade * a;
            }
    }
    for (int j = 0; j < V::kCarH; j++)
        for (int i = 0; i < V::kCarW; i++) {
            const size_t k = size_t(j / 2) * size_t(kW) + size_t(i / 2);
            const float fx = float(i & 1) * .5f, fy = float(j & 1) * .5f;
            const auto mix = [&](const std::vector<float>& s) { return (s[k] * (1 - fx) + s[k + 1] * fx) * (1 - fy) + (s[k + size_t(kW)] * (1 - fx) + s[k + size_t(kW) + 1] * fx) * fy; };
            const float through = mix(clear);
            if (through > .998f) continue;
            const float own = mix(light);
            uint32_t& px = page[size_t(V::kCarY + j) * size_t(width) + size_t(V::kCarX + i)];
            uint32_t out = px & 0xFF000000u;
            for (int s = 0; s < 24; s += 8) out |= uint32_t(std::clamp(float(px >> s & 255) * through + own, 0.f, 255.f)) << s;
            px = out;
        }
}

} // namespace gt2game
