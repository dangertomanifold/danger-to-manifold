#pragma once
// The fire of a pop at the exhaust tips: game/audio/exhaust_pops.h decides when, this draws it. Additive cones
// in the car's model space (x right, y up, +z behind the car, metres), like the lamp beams of headlights.h.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gt2view/scene_types.h"

namespace gt2view {

class ExhaustFlame {
public:
    static constexpr int kTips = 2, kLayers = 3, kSegments = 8, kSections = 6, kDisc = 12;
    static constexpr uint32_t kVertexBudget = kTips * kLayers * kSegments * kSections * 6 + 2 * kDisc * 3;

    void Light(float power, bool antilag) { // a pop: 0..1; a new one takes over from a weaker rest of the last
        if (power < Strength(0)) return;
        power_ = std::clamp(power, 0.f, 1.f), age_ = 0, life_ = (antilag ? 4.5f : 3.f) + 1.5f * power_;
        seed_ = seed_ * 1103515245u + 12345u;
    }
    void Step() { age_ += 1; } // once per 30 Hz step, before Light
    void Reset() { power_ = 0; }
    void Place(float left, float right, float y, float z) { tipX_[0] = left, tipX_[1] = right, tipY_ = y, tipZ_ = z; } // the car's tailpipes
    std::array<std::array<float, 3>, kTips> Tips() const { return {{{tipX_[0], tipY_, tipZ_}, {tipX_[1], tipY_, tipZ_}}}; }
    float Strength(float ahead) const { // ahead: the part of a step the picture is past the last one
        const float t = (age_ + ahead) / life_;
        return power_ <= 0 || t >= 1 ? 0.f : power_ * (1 - t * t);
    }

    std::vector<SceneVertex> Geometry(float ahead) const {
        const float strength = Strength(ahead);
        std::vector<SceneVertex> out;
        if (strength <= 0.02f) return out;
        out.reserve(kVertexBudget);
        const float grow = std::min(1.f, .55f + .45f * (age_ + ahead)); // it shoots out within a step
        auto vertex = [&](float x, float y, float z, float r, float g, float b) {
            SceneVertex v{};
            v.pos[0] = x, v.pos[1] = y, v.pos[2] = z, v.color[0] = r, v.color[1] = g, v.color[2] = b;
            return v;
        };
        for (int tip = 0; tip < kTips; tip++) {
            const float length = (.22f + .75f * strength) * grow * (.8f + .4f * Noise(tip)), swell = .035f + .075f * strength;
            for (int layer = 0; layer < kLayers; layer++) { // from the outside in: orange, yellow, a blue-white heart
                static constexpr float kWide[] = {1.f, .62f, .32f}, kLong[] = {1.f, .72f, .4f};
                static constexpr float kColour[][3] = {{.62f, .20f, .03f}, {.60f, .36f, .09f}, {.42f, .50f, .80f}};
                auto ring = [&](int j, int section) {
                    const float t = float(section) / kSections, a = float(j % kSegments) * 6.2831853f / kSegments;
                    const float lick = 1 + .35f * (Noise(16 + tip * 64 + section * kSegments + j % kSegments) - .5f) * t;
                    const float radius = (.026f + (swell - .026f) * std::sin(std::min(1.f, t * 1.7f) * 1.5707963f)) * std::pow(std::max(0.f, 1 - t), .85f) * kWide[layer] * lick;
                    const float fade = (1 - t) * (1 + .6f * t) * std::min(1.f, .45f + strength);
                    return vertex(tipX_[tip] + radius * std::cos(a), tipY_ + radius * std::sin(a) + .05f * t * t * length, tipZ_ + length * kLong[layer] * t,
                                  kColour[layer][0] * fade, kColour[layer][1] * fade * (1 - .45f * t), kColour[layer][2] * fade * (1 - t));
                };
                for (int section = 0; section < kSections; section++)
                    for (int j = 0; j < kSegments; j++) {
                        const auto a = ring(j, section), b = ring(j + 1, section), c = ring(j, section + 1), d = ring(j + 1, section + 1);
                        out.insert(out.end(), {a, b, c, b, d, c});
                    }
            }
        }
        const float x = (tipX_[0] + tipX_[1]) / 2, glow = .30f * strength, wide = .30f + .35f * strength;
        for (int j = 0; j < kDisc; j++) { // light on the bumper's air and on the road
            const float a = float(j) * 6.2831853f / kDisc, b = float(j + 1) * 6.2831853f / kDisc;
            out.push_back(vertex(x, tipY_, tipZ_ + .19f, glow, glow * .5f, glow * .16f));
            for (float at : {a, b}) out.push_back(vertex(x + wide * std::cos(at), tipY_ + wide * .8f * std::sin(at), tipZ_ + .19f, 0, 0, 0));
            out.push_back(vertex(x, kRoadY, tipZ_ + .35f, glow, glow * .5f, glow * .16f));
            for (float at : {a, b}) out.push_back(vertex(x + 1.6f * wide * std::cos(at), kRoadY, tipZ_ + .35f + 1.6f * wide * std::sin(at), 0, 0, 0));
        }
        return out;
    }

private:
    // The twin tailpipe of the E46 body (both the plain and the M-Tech II one). Place() sets those of other cars.
    float tipX_[kTips] = {-.561f, -.477f}, tipY_ = .068f, tipZ_ = 2.21f;
    static constexpr float kRoadY = -.115f;
    float Noise(int i) const {
        uint32_t h = (seed_ + uint32_t(i) * 2654435761u) * 2246822519u;
        h = (h ^ h >> 13) * 3266489917u;
        return float((h ^ h >> 16) & 0xFFFF) / 65535.f;
    }
    float power_ = 0, age_ = 0, life_ = 1;
    uint32_t seed_ = 46;
};

} // namespace gt2view
