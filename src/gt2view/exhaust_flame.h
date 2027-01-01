#pragma once
// The fire of a pop at the exhaust tips: game/audio/exhaust_pops.h decides when, this draws it. Additive cones
// in the car's model space (x right, y up, +z behind the car, metres), like the lamp beams of headlights.h.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "gt2view/scene_types.h"

namespace gt2view {

class ExhaustFlame {
public:
    static constexpr int kSides = 2, kSideTips = 2, kTips = kSides * kSideTips, kLayers = 3, kSegments = 8, kSections = 6, kDisc = 12;
    static constexpr uint32_t kVertexBudget = kSideTips * kLayers * kSegments * kSections * 6 + kSides * 2 * kDisc * 3;
    static constexpr int kLongest = 54; // steps of a long flame
    using Tip = std::array<float, 3>; // x right, y up, z back

    // A pop: 0..1; a new one takes over from a weaker rest of the last. A car with pipes on both sides spits from the left, the right
    // or now and then from both. `hot`: late ignition off the throttle, a longer and fatter one.
    void Light(float power, bool antilag, bool hot = false) {
        const float life = (antilag ? 4.5f : 3.f) + 1.5f * std::clamp(power, 0.f, 1.f) + (hot ? 2.f : 0.f);
        for (const int side : Drawn()) Start(banks_[size_t(side)], power, life, hot ? 1.45f : 1.f, false);
    }
    void LightLong(int steps) { // the fuel goes on burning behind the car: it licks and sinks, and ends when the throttle opens
        for (const int side : Drawn()) Start(banks_[size_t(side)], 1, float(std::clamp(steps, 12, kLongest)), 1.35f, true);
    }
    void Cut() { for (Bank& b : banks_) if (b.lasts) b.life = std::min(b.life, b.age + 3); } // the throttle is open again
    void Step() { for (Bank& b : banks_) b.age += 1; } // once per 30 Hz step, before Light
    void Reset() { for (Bank& b : banks_) b.power = 0; }
    void Place(float left, float right, float y, float z) { // the car's tailpipes: two next to each other, one on each side, or the edges of a single one
        const std::array<Tip, 2> two{Tip{left, y, z}, Tip{right, y, z}};
        if (right - left < .06f) Place(std::array<Tip, 1>{Tip{(left + right) / 2, y, z}}); // one pipe has one flame, from its middle
        else Place(two);
    }
    void Place(std::span<const Tip> tips) {
        for (Bank& b : banks_) b.tips = 0;
        const bool sides = std::any_of(tips.begin(), tips.end(), [](const Tip& t) { return t[0] < -.1f; }) && std::any_of(tips.begin(), tips.end(), [](const Tip& t) { return t[0] > .1f; });
        for (const Tip& t : tips) {
            Bank& b = banks_[sides && t[0] > 0];
            if (b.tips < kSideTips) b.tip[size_t(b.tips++)] = t;
        }
    }
    bool BothSides() const { return banks_[1].tips > 0; }
    std::array<Tip, 2> Tips() const { // where it smokes: one of each side, or the two that are next to each other
        const Bank& a = banks_[0];
        return {a.tip[0], BothSides() ? banks_[1].tip[0] : a.tip[size_t(std::max(0, a.tips - 1))]};
    }
    float Strength(float ahead) const { return std::max(StrengthOf(0, ahead), StrengthOf(1, ahead)); } // ahead: the part of a step the picture is past the last one
    float StrengthOf(int side, float ahead) const {
        const Bank& b = banks_[size_t(side)];
        const float t = (b.age + ahead) / b.life;
        if (b.power <= 0 || b.tips == 0 || t >= 1) return 0;
        if (!b.lasts) return b.power * (1 - t * t);
        const float beat = b.age + ahead, flicker = .5f + .25f * std::sin(beat * 1.9f) + .25f * std::sin(beat * 3.1f + 1);
        return b.power * std::min({1.f, (1 - t) * 3, 1.f - .35f * t}) * (.62f + .38f * flicker);
    }

    std::vector<SceneVertex> Geometry(float ahead) const {
        std::vector<SceneVertex> out;
        if (Strength(ahead) <= 0.02f) return out;
        out.reserve(kVertexBudget);
        int burning = 0;
        for (int side = 0; side < kSides; side++) if (StrengthOf(side, ahead) > 0.02f) burning += banks_[size_t(side)].tips;
        const bool many = burning > kSideTips; // more pipes at once are drawn with half the corners each: never dearer than two
        for (int side = 0; side < kSides; side++) if (const float strength = StrengthOf(side, ahead); strength > 0.02f) Draw(out, side, strength, ahead, many ? 6 : kSegments, many ? 4 : kSections);
        return out;
    }

private:
    struct Bank { // the pipes of one side, they burn together
        std::array<Tip, kSideTips> tip{};
        int tips = 0;
        float power = 0, age = 0, life = 1, reach = 1;
        bool lasts = false;
    };
    void Start(Bank& b, float power, float life, float reach, bool lasts) {
        const float now = StrengthOf(int(&b - banks_.data()), 0);
        if (power < now || (b.lasts && !lasts && now > 0)) return; // a shot does not blow a long flame out
        b.power = std::clamp(power, 0.f, 1.f), b.age = 0, b.life = life, b.reach = reach, b.lasts = lasts;
        seed_ = seed_ * 1103515245u + 12345u;
    }
    std::vector<int> Drawn() { // whose turn it is
        if (!BothSides()) return {0};
        seed_ = seed_ * 1103515245u + 12345u;
        const uint32_t r = (seed_ >> 16) % 100;
        return r < 38 ? std::vector<int>{0} : r < 76 ? std::vector<int>{1} : std::vector<int>{0, 1};
    }
    static SceneVertex Vertex(float x, float y, float z, float r, float g, float b) {
        SceneVertex v{};
        v.pos[0] = x, v.pos[1] = y, v.pos[2] = z, v.color[0] = r, v.color[1] = g, v.color[2] = b;
        return v;
    }
    void Draw(std::vector<SceneVertex>& out, int side, float strength, float ahead, int segments, int sections) const {
        const Bank& bank = banks_[size_t(side)];
        const float grow = std::min(1.f, .55f + .45f * (bank.age + ahead)); // it shoots out within a step
        const int beat = bank.lasts ? int(bank.age) * 4096 : 0; // a long one licks anew in every step
        float x = 0, y = 0, z = -1e9f;
        for (int k = 0; k < bank.tips; k++) {
            const Tip& at = bank.tip[size_t(k)];
            x += at[0] / float(bank.tips), y += at[1] / float(bank.tips), z = std::max(z, at[2]);
            const int tip = side * kSideTips + k;
            const float length = (.22f + .75f * strength) * bank.reach * grow * (.8f + .4f * Noise(beat + tip)), swell = .035f + .075f * strength * bank.reach;
            for (int layer = 0; layer < kLayers; layer++) { // from the outside in: orange, yellow, a blue-white heart
                static constexpr float kWide[] = {1.f, .62f, .32f}, kLong[] = {1.f, .72f, .4f};
                static constexpr float kColour[][3] = {{.62f, .20f, .03f}, {.60f, .36f, .09f}, {.42f, .50f, .80f}};
                std::array<std::array<SceneVertex, kSegments + 1>, kSections + 1> ring;
                for (int section = 0; section <= sections; section++) {
                    const float t = float(section) / float(sections), fade = (1 - t) * (1 + .6f * t) * std::min(1.f, .45f + strength);
                    const float round = (.026f + (swell - .026f) * std::sin(std::min(1.f, t * 1.7f) * 1.5707963f)) * std::pow(1 - t, .85f) * kWide[layer];
                    for (int j = 0; j < segments; j++) {
                        const float a = float(j) * 6.2831853f / float(segments);
                        const float radius = round * (1 + .35f * (Noise(beat + 16 + tip * 64 + section * kSegments + j) - .5f) * t);
                        ring[size_t(section)][size_t(j)] = Vertex(at[0] + radius * std::cos(a), at[1] + radius * std::sin(a) + .05f * t * t * length, at[2] + length * kLong[layer] * t,
                                                                  kColour[layer][0] * fade, kColour[layer][1] * fade * (1 - .45f * t), kColour[layer][2] * fade * (1 - t));
                    }
                    ring[size_t(section)][size_t(segments)] = ring[size_t(section)][0];
                }
                for (size_t section = 0; section < size_t(sections); section++)
                    for (size_t j = 0; j < size_t(segments); j++) {
                        const auto &a = ring[section][j], &b = ring[section][j + 1], &c = ring[section + 1][j], &d = ring[section + 1][j + 1];
                        out.insert(out.end(), {a, b, c, b, d, c});
                    }
            }
        }
        const float glow = .30f * strength, wide = .30f + .35f * strength;
        for (int j = 0; j < kDisc; j++) { // light on the bumper's air and on the road
            const float a = float(j) * 6.2831853f / kDisc, b = float(j + 1) * 6.2831853f / kDisc;
            out.push_back(Vertex(x, y, z + .19f, glow, glow * .5f, glow * .16f));
            for (float at : {a, b}) out.push_back(Vertex(x + wide * std::cos(at), y + wide * .8f * std::sin(at), z + .19f, 0, 0, 0));
            out.push_back(Vertex(x, kRoadY, z + .35f, glow, glow * .5f, glow * .16f));
            for (float at : {a, b}) out.push_back(Vertex(x + 1.6f * wide * std::cos(at), kRoadY, z + .35f + 1.6f * wide * std::sin(at), 0, 0, 0));
        }
    }
    static constexpr float kRoadY = -.115f;
    float Noise(int i) const {
        uint32_t h = (seed_ + uint32_t(i) * 2654435761u) * 2246822519u;
        h = (h ^ h >> 13) * 3266489917u;
        return float((h ^ h >> 16) & 0xFFFF) / 65535.f;
    }
    // The twin tailpipe of the E46 body (both the plain and the M-Tech II one). Place() sets those of other cars.
    std::array<Bank, kSides> banks_{Bank{{Tip{-.561f, .068f, 2.21f}, Tip{-.477f, .068f, 2.21f}}, 2}, Bank{}};
    uint32_t seed_ = 46;
};

// When an engine with a lot of overrun (the ignition far behind the piston off the throttle) lights the whole exhaust: now and then,
// as the throttle closes at high revs, never twice within a quarter of a minute.
class OverrunFlame {
public:
    static constexpr int kPause = 450; // steps
    // `chance`: 0..99, a new one in every step. Returns the steps of a flame that starts now, else 0.
    int Step(bool much, int degrees, bool closed, float revs, int chance) {
        if (pause_ > 0) pause_--;
        if (!closed) { held_ = std::min(held_ + 1, 30), wait_ = -1; return 0; }
        if (held_ >= 12 && much && revs > .62f && pause_ == 0 && chance < (degrees >= 35 ? 22 : 14)) wait_ = 3; // the fuel needs a moment to the end of the pipe
        held_ = 0;
        if (wait_ < 0 || wait_-- > 0) return 0;
        pause_ = kPause;
        return 34 + chance % 7 * 3; // 1.1 to 1.7 s
    }
    void Reset() { *this = {}; }

private:
    int pause_ = 0, held_ = 0, wait_ = -1;
};

} // namespace gt2view
