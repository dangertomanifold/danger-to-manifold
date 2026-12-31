#pragma once
// Smoke of our own in place of the original's 32 x 32 additive sprites: soft puffs that leave the tyre with some of
// the car's speed, are braked by the air, grow, rise and thin out. The hotter a sliding tyre gets, the denser and longer lived they
// are. The same puffs make the dust beside the road and the exhaust smoke of a worn engine or a rich diesel. World axes, metres.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gt2view/scene_types.h"

namespace gt2view {

// How much a tyre on tarmac slides, 0..1: spinning or locked (slip ratio), or sideways (slip angle, degrees). The levels of the
// original's own sprites stay at the same number from a rolling tyre to a burning one.
inline float TyreSlide(float ratio, float degrees, float speed) { // speed of the car, m/s
    degrees = std::abs(degrees);
    if (degrees > 90) degrees = std::abs(180 - degrees);
    const float moving = std::clamp((speed - 1) / 4, 0.f, 1.f);
    const float along = std::clamp((std::abs(ratio) - .11f) / .34f, 0.f, 1.f) * (ratio < 0 ? 1.f : moving); // negative: the engine spins it
    const float across = std::clamp((degrees - 7.f) / 18.f, 0.f, 1.f) * moving;
    return std::min(1.f, std::sqrt(along * along + across * across));
}

// What a graphics card has to draw is not the number of puffs but the area they cover, over and over. `screens` limits it: how
// many whole pictures all puffs together may cover (0 = no limit). `lensY` and `aspect`: the projection (1 / tan of half the
// vertical angle, width / height). `clearLens`: puffs thin out further from the camera, before they fill the picture.
struct SmokeBudget {
    float screens = 0, lensY = 1, aspect = 1.7778f;
    bool clearLens = false;
};

class SmokeCloud {
public:
    static constexpr int kPuffs = 320, kTexture = 128, kTextures = 4;
    static constexpr float kStep = 1.f / 30;
    using Vec = std::array<float, 3>;

    struct Puff {
        Vec now{}, before{}, velocity{}, colour{1, 1, 1};
        float rank = 0; // 0..1, the order in which puffs give way when the picture is full of them
        float age = 0, life = 0, from = 0, to = 0, alpha = 0, angle = 0, spin = 0, rise = 0, ground = -1e6f; // ground: the road under it
        int texture = 0;
    };

    void Reset() { puffs_ = {}, tyres_ = {}, next_ = 0; }
    size_t Count() const { return size_t(std::count_if(puffs_.begin(), puffs_.end(), [](const Puff& p) { return p.life > 0; })); }

    void Step() { // before the step's emissions
        for (Puff& p : puffs_) {
            if (p.life <= 0) continue;
            p.before = p.now;
            if ((p.age += kStep) >= p.life) { p.life = 0; continue; }
            const float drag = std::exp(-2.6f * std::min(1.f, .08f + p.age / .55f) * kStep); // the car's wake holds a fresh puff back
            p.velocity[0] *= drag, p.velocity[2] *= drag;
            p.velocity[1] += (p.rise - p.velocity[1]) * (1 - drag);
            for (size_t i = 0; i < 3; i++) p.now[i] += p.velocity[i] * kStep;
            p.angle += p.spin * kStep;
        }
    }

    // One wheel in one step: `at` where it touches the road, `slide` 0..1 of the tyre, `dust` 0..1 of loose ground.
    void Tyre(size_t wheel, const Vec& at, float slide, float dust) {
        if (wheel >= tyres_.size()) tyres_.resize(wheel + 1);
        Contact& t = tyres_[wheel];
        t.heat += (slide - t.heat) * (slide > t.heat ? .10f : .05f);
        const Vec last = t.known ? t.at : at;
        t.at = at, t.known = true;
        const float moved = Length(at, last);
        if (moved > 6) return; // a new start, not driving
        const float amount = dust > 0 ? dust * std::min(1.f, moved / .5f) : slide * (.3f + .7f * t.heat);
        if (amount <= 0) { t.carry = 0; return; }
        t.carry += (dust > 0 ? amount : std::sqrt(amount)) * (.55f + moved / .8f);
        const int puffs = std::min(3, int(t.carry));
        t.carry = std::min(1.f, t.carry - float(puffs));
        for (int i = 0; i < puffs; i++) {
            const float part = (float(i) + Random()) / float(puffs);
            Puff& p = New();
            for (size_t k = 0; k < 3; k++) {
                p.now[k] = last[k] + (at[k] - last[k]) * part + (k == 1 ? .10f : (Random() - .5f) * .16f);
                p.velocity[k] = k == 1 ? .35f + .5f * Random() : (at[k] - last[k]) / kStep * (dust > 0 ? .22f : .66f) + (Random() - .5f) * 1.4f;
            }
            p.rise = dust > 0 ? .1f : .45f;
            p.life = (dust > 0 ? .8f : .9f + 2.1f * amount) * (.8f + .4f * Random());
            p.from = dust > 0 ? .16f : .20f + .14f * amount, p.to = dust > 0 ? .8f + .5f * amount : .8f + 1.8f * amount;
            p.alpha = dust > 0 ? .10f + .20f * amount : .18f + .47f * amount;
            p.ground = at[1];
            if (dust > 0) p.colour = {.62f, .53f, .40f};
            else p.colour = {.93f, .94f, .96f};
            p.before = p.now;
        }
    }

    // Exhaust smoke, one tailpipe in one step: `velocity` of the pipe's mouth in the world (the car's own and the gas).
    void Exhaust(const Vec& at, const Vec& last, const Vec& velocity, float amount, const Vec& colour, float dense, float ground, float linger = 1) {
        if (amount <= .02f) return;
        exhaust_ += amount * (.5f + Length(at, last) / 1.1f);
        const int puffs = std::min(3, int(exhaust_));
        exhaust_ = std::min(1.f, exhaust_ - float(puffs));
        for (int i = 0; i < puffs; i++) {
            const float part = (float(i) + Random()) / float(puffs);
            Puff& p = New();
            for (size_t k = 0; k < 3; k++) p.now[k] = last[k] + (at[k] - last[k]) * part, p.velocity[k] = velocity[k] + (Random() - .5f) * .8f + (k == 1 ? .8f + .7f * amount : 0.f);
            p.rise = .8f, p.life = linger * (.8f + 1.0f * amount) * (.8f + .4f * Random());
            p.from = .11f + .15f * amount, p.to = .65f + 1.05f * amount, p.alpha = std::min(.88f, dense * (.24f + .52f * amount)), p.colour = colour, p.ground = ground;
            p.before = p.now;
        }
    }

    void Impact(const Vec& at, float strength) {
        for (int i = 0; i < 4 + int(4 * strength); i++) {
            Puff& p = New();
            for (size_t k = 0; k < 3; k++) p.now[k] = at[k], p.velocity[k] = (Random() - .5f) * 4 + (k == 1 ? 1.f : 0.f);
            p.rise = .3f, p.life = .7f + .6f * Random(), p.from = .15f, p.to = .7f + .5f * strength, p.alpha = .22f, p.colour = {.80f, .80f, .80f};
            p.before = p.now;
        }
    }

    using Budget = SmokeBudget;
    static Budget Quality(int quality, float lensY, float aspect) { // 0 low, 1 medium, 2 high
        return {quality <= 0 ? 6.f : quality == 1 ? 12.f : 0.f, lensY, aspect, quality < 2};
    }

    // The part of the picture the squares touch, x0 y0 x1 y1 in fractions of it from the top left (DrawItem::scissor).
    static std::array<float, 4> Area(const std::vector<SceneVertex>& vertices, const float mvp[16]) {
        std::array<float, 4> area{1, 1, 0, 0};
        for (const SceneVertex& v : vertices) {
            const auto row = [&](int r) { return mvp[r] * v.pos[0] + mvp[4 + r] * v.pos[1] + mvp[8 + r] * v.pos[2] + mvp[12 + r]; };
            const float w = row(3);
            if (w < .05f) return {0, 0, 1, 1};
            for (int k = 0; k < 2; k++) {
                const float at = std::clamp(row(k) / w * .5f + .5f, 0.f, 1.f);
                area[size_t(k)] = std::min(area[size_t(k)], at), area[size_t(k) + 2] = std::max(area[size_t(k) + 2], at);
            }
        }
        return area;
    }

    // Camera-facing squares, the farthest first. `ahead` 0..1 from the step before to the last one; `light` of the scene.
    std::vector<SceneVertex> Geometry(const float eye[3], const float right[3], const float up[3], const float forward[3], float ahead, const Vec& light,
                                      uint32_t texels, const Budget& budget = {}) const {
        std::array<std::pair<float, const Puff*>, kPuffs> order;
        std::array<float, kPuffs> covers{};
        size_t count = 0;
        for (const Puff& p : puffs_) {
            if (p.life <= 0) continue;
            float depth = 0;
            for (size_t k = 0; k < 3; k++) depth += (p.before[k] + (p.now[k] - p.before[k]) * ahead - eye[k]) * forward[k];
            if (depth > .6f && depth < 400) order[count++] = {depth, &p};
        }
        std::sort(order.begin(), order.begin() + ptrdiff_t(count), [](const auto& a, const auto& b) { return a.first > b.first; });
        const auto part = [&](const Puff& p) { return std::clamp((p.age - kStep * (1 - ahead)) / p.life, 0.f, 1.f); };
        const auto size = [](const Puff& p, float t) { return p.from + (p.to - p.from) * (1 - std::exp(-2.8f * t)) / .939f; };
        const auto lens = [&](float depth, float half) { // no wall of smoke in the lens
            return budget.clearLens ? std::clamp((depth - .6f - half * .6f) / (1.3f + half * .5f), 0.f, 1.f) : std::clamp((depth - .6f - half * .5f) / 1.3f, 0.f, 1.f);
        };
        float keep = 1; // the share of the large puffs that stays
        if (budget.screens > 0) {
            float all = 0;
            for (size_t i = 0; i < count; i++) {
                const auto& [depth, puff] = order[i];
                const float half = size(*puff, part(*puff)), scale = budget.lensY / depth;
                if (lens(depth, half) <= 0) continue;
                float x = 0, y = 0;
                for (size_t k = 0; k < 3; k++) {
                    const float to = puff->before[k] + (puff->now[k] - puff->before[k]) * ahead - eye[k];
                    x += to * right[k], y += to * up[k];
                }
                const auto inside = [](float at, float reach) { return std::max(0.f, std::min(1.f, at + reach) - std::max(-1.f, at - reach)) / 2; };
                all += covers[i] = inside(x * scale / budget.aspect, half * scale / budget.aspect) * inside(y * scale, half * scale);
            }
            keep = std::clamp(budget.screens / std::max(all, 1e-6f), .25f, 1.f);
        }
        std::vector<SceneVertex> out;
        out.reserve(count * 6);
        for (size_t i = 0; i < count; i++) {
            const auto& [depth, puff] = order[i];
            const Puff& p = *puff;
            const float t = part(p), half = size(p, t);
            const float thin = std::min(1.f, t * p.life / .035f) * std::pow(1 - t, 1.35f);
            float alpha = p.alpha * thin * lens(depth, half);
            if (keep < 1 && covers[i] > .004f) { // some go, the others hide what those did; a puff comes and goes softly
                const float stays = std::clamp((keep * 1.2f - p.rank) / .2f, 0.f, 1.f) * std::min(1.f, (covers[i] - .004f) / .004f)
                                  + std::max(0.f, 1 - (covers[i] - .004f) / .004f);
                alpha = std::min(.85f, 1 - std::pow(1 - std::min(alpha, .99f), 1 / keep)) * stays;
            }
            if (alpha < .004f) continue;
            float centre[3];
            for (size_t a = 0; a < 3; a++) centre[a] = p.before[a] + (p.now[a] - p.before[a]) * ahead;
            centre[1] = std::max(centre[1], p.ground + .74f * half); // it rolls over the road instead of being cut by it
            const float s = std::sin(p.angle) * half, c = std::cos(p.angle) * half;
            const float corner[4][2] = {{-c + s, -s - c}, {c + s, s - c}, {c - s, s + c}, {-c - s, -s + c}}; // turned square
            static constexpr float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (int k : {0, 1, 2, 0, 2, 3}) {
                SceneVertex v{};
                for (size_t a = 0; a < 3; a++) {
                    v.pos[a] = centre[a] + corner[k][0] * right[a] + corner[k][1] * up[a];
                    v.color[a] = std::min(1.f, p.colour[a] * light[a] * (1 + .10f * (corner[k][1] / half))); // lit from above
                }
                v.texel[0] = uv[k][0] * kTexture, v.texel[1] = uv[k][1] * kTexture;
                v.page = texels + uint32_t(p.texture) * kTexture * kTexture, v.clut = uint32_t(kTexture) | uint32_t(kTexture) << 16;
                v.flags = kTextured | kExternalTexture | kReconstructedUi | kModelClampU | kModelClampV; // filtered, straight alpha
                v.coverage = alpha;
                out.push_back(v);
            }
        }
        return out;
    }

    // The puffs' pictures: a round cloud eaten away by layered noise, four of them in a row.
    static std::vector<uint32_t> Textures() {
        std::vector<uint32_t> out(size_t(kTextures) * kTexture * kTexture);
        const auto lattice = [](int x, int y, int seed) {
            uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(seed) * 2246822519u;
            h = (h ^ h >> 13) * 1274126177u;
            return float((h ^ h >> 16) & 0xFFFF) / 65535.f;
        };
        const auto noise = [&](float x, float y, int seed) {
            const int ix = int(std::floor(x)), iy = int(std::floor(y));
            float fx = x - float(ix), fy = y - float(iy);
            fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
            const float a = lattice(ix, iy, seed), b = lattice(ix + 1, iy, seed), c = lattice(ix, iy + 1, seed), d = lattice(ix + 1, iy + 1, seed);
            return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
        };
        for (int n = 0; n < kTextures; n++)
            for (int y = 0; y < kTexture; y++)
                for (int x = 0; x < kTexture; x++) {
                    const float u = (float(x) + .5f) / kTexture, v = (float(y) + .5f) / kTexture;
                    float cloud = 0, weight = .5f;
                    for (int octave = 0, scale = 4; octave < 4; octave++, scale *= 2, weight /= 2)
                        cloud += weight * noise(u * float(scale), v * float(scale), n * 16 + octave);
                    const float dx = u * 2 - 1, dy = v * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
                    const float edge = std::clamp((1 - r - (cloud - .47f) * 1.1f * std::sqrt(r)) * 1.5f, 0.f, 1.f);
                    const float rim = std::clamp((1 - r) * 8, 0.f, 1.f); // nothing reaches the square's edge
                    const float alpha = edge * edge * (3 - 2 * edge) * rim * std::clamp(.55f + 1.0f * (cloud - .25f), .3f, 1.f);
                    const uint32_t shade = uint32_t(std::clamp(232 + 110 * (cloud - .47f), 170.f, 255.f));
                    out[(size_t(n) * kTexture + size_t(y)) * kTexture + size_t(x)] = shade * 0x10101u | uint32_t(alpha * 255 + .5f) << 24;
                }
        return out;
    }

private:
    struct Contact { Vec at{}; float heat = 0, carry = 0; bool known = false; };
    static float Length(const Vec& a, const Vec& b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
    float Random() {
        seed_ ^= seed_ << 13, seed_ ^= seed_ >> 17, seed_ ^= seed_ << 5;
        return float(seed_ & 0xFFFFFF) / 16777216.f;
    }
    Puff& New() { // the oldest gives way
        Puff& p = puffs_[next_];
        next_ = (next_ + 1) % kPuffs;
        p = {};
        p.angle = Random() * 6.2831853f, p.spin = (Random() - .5f) * 1.2f, p.texture = int(Random() * kTextures), p.rank = Random();
        return p;
    }
    std::array<Puff, kPuffs> puffs_{};
    std::vector<Contact> tyres_;
    size_t next_ = 0;
    float exhaust_ = 0;
    uint32_t seed_ = 0x2F6E2B1;
};

} // namespace gt2view
