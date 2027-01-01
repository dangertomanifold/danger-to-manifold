#pragma once
// The shapes of the Styling parts (gt2formats/styling.h), in metres of the car's own model file: +x right, +y up, -z the nose.
#include <array>
#include <cmath>
#include <string_view>
#include <iterator>
#include <vector>

#include "gt2formats/styling.h"
#include "gt2view/car_looks.h"
#include "gt2view/scene_types.h"

namespace gt2view::styling {
struct Ring { float x, y, z, radius; }; // around a reflector; the other side of the car mirrors it
struct Lamps { std::string_view cars; std::array<Ring, 2> rings; };
// Between the reflector and the outer glass, on the rim of the lamp's own inner glass.
inline constexpr Lamps kLamps[] = {
    {"zbf8n zbf8r zbm3n", {{{.4208f, .4869f, -1.9262f, .0535f}, {.5703f, .4868f, -1.8832f, .0545f}}}}, // the coupe's front
    {"zbe8n zbe8r", {{{.4209f, .4859f, -1.9010f, .0535f}, {.5703f, .4864f, -1.8616f, .0545f}}}},        // the saloon's
};
inline const Lamps* LampsOf(std::string_view model) {
    if (model.size() == 5) for (const Lamps& l : kLamps) if (l.cars.find(model) != l.cars.npos) return &l;
    return nullptr;
}

// The parts of one car, one after the other: as they look by day, with the lights on, and the light around them (additive).
struct Shapes { std::vector<SceneVertex> day, lit, glow; };

inline void AppendAngelEyes(Shapes& out, const Lamps& lamps) {
    constexpr int kSides = 28, kRound = 5, kGlow = 24;
    constexpr float kTube = .0034f, kTurn = 6.2831853f;
    for (const float side : {-1.f, 1.f}) for (const Ring& ring : lamps.rings) {
        const auto tube = [&](int i, int j, bool lit) {
            const float a = kTurn * float(i % kSides) / kSides, b = kTurn * (float(j % kRound) + .25f) / kRound;
            const float r = ring.radius + kTube * std::cos(b), front = std::sin(b); // front: towards the glass
            SceneVertex v{};
            v.pos[0] = side * ring.x + r * std::cos(a), v.pos[1] = ring.y + r * std::sin(a), v.pos[2] = ring.z - kTube * front;
            const float shade = lit ? 1.f : .80f + .12f * std::max(front, 0.f) + .06f * std::sin(a);
            v.color[0] = shade * .965f, v.color[1] = shade * .985f, v.color[2] = shade;
            return v;
        };
        for (const bool lit : {false, true})
            for (int i = 0; i < kSides; i++) for (int j = 0; j < kRound; j++)
                for (const auto& [m, n] : {std::array{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}) (lit ? out.lit : out.day).push_back(tube(i + m, j + n, lit));
        // The lamp's black mask: a shallow dish from the ring to the projector's lens.
        const auto mask = [&](int i, float share, float depth, float grey) {
            const float a = kTurn * float(i % kSides) / kSides;
            SceneVertex v{};
            v.pos[0] = side * ring.x + ring.radius * share * std::cos(a), v.pos[1] = ring.y + ring.radius * share * std::sin(a), v.pos[2] = ring.z + depth;
            v.color[0] = v.color[1] = v.color[2] = grey * (1 - .35f * std::sin(a)); // lit on its lower side, as a hollow is
            return v;
        };
        for (auto* to : {&out.day, &out.lit})
            for (int i = 0; i < kSides; i++) {
                const auto a = mask(i, 1, .001f, .13f), b = mask(i + 1, 1, .001f, .13f), c = mask(i, .66f, .006f, .045f), d = mask(i + 1, .66f, .006f, .045f);
                for (const auto& v : {a, b, c, b, d, c}) to->push_back(v);
            }
        const auto glow = [&](int i, float r, float light) {
            const float a = kTurn * float(i % kGlow) / kGlow;
            SceneVertex v{};
            v.pos[0] = side * ring.x + r * std::cos(a), v.pos[1] = ring.y + r * std::sin(a), v.pos[2] = ring.z;
            v.color[0] = light * .86f, v.color[1] = light * .93f, v.color[2] = light;
            return v;
        };
        // Light is added in linear space, so it has to die away much faster than it looks.
        const float reach[][2] = {{.45f, .004f}, {.6f, .02f}, {.8f, .09f}, {1, .34f}, {1.15f, .12f}, {1.3f, .042f}, {1.5f, .010f}, {1.7f, .0022f}, {1.95f, 0}};
        constexpr int kBands = int(std::size(reach)) - 1;
        float bands[kBands + 1][2];
        for (int i = 0; i <= kBands; i++) bands[i][0] = reach[i][0] * ring.radius, bands[i][1] = reach[i][1];
        for (int i = 0; i < kGlow; i++) for (int band = 0; band < kBands; band++) {
            const auto a = glow(i, bands[band][0], bands[band][1]), b = glow(i + 1, bands[band][0], bands[band][1]);
            const auto c = glow(i, bands[band + 1][0], bands[band + 1][1]), d = glow(i + 1, bands[band + 1][0], bands[band + 1][1]);
            for (const auto& v : {a, b, c, b, d, c}) out.glow.push_back(v);
        }
    }
}

// `styling` = StylingBits of the car's configuration. Empty: nothing of it has a shape on this model.
inline Shapes Build(std::string_view model, uint32_t styling) {
    using gt2::styling::Kind;
    Shapes out;
    if (gt2::styling::Fitted(styling, gt2::styling::PartOf(Kind::kAngelEyes))) if (const Lamps* lamps = LampsOf(model)) AppendAngelEyes(out, *lamps);
    return out;
}
} // namespace gt2view::styling
