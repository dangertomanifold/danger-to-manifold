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

// A strip along the top of the windscreen with a name on it. The letters are strokes on a grid of 4 x 6, sheared a little.
struct Strip { const char* name; std::array<float, 3> ground, letters; };
inline constexpr Strip kStripLooks[] = { // by the option's value (styling.h, kStrips)
    {"", {}, {}},
    {"", {.012f, .012f, .014f}, {}},
    {"BREMBO", {.60f, .012f, .016f}, {.95f, .95f, .95f}},
    {"BILSTEIN", {.010f, .07f, .30f}, {.98f, .80f, .05f}},
    {"HKS", {.012f, .012f, .014f}, {.95f, .95f, .95f}},
    {"SPARCO", {.015f, .10f, .42f}, {.95f, .95f, .95f}},
    {"RECARO", {.90f, .90f, .90f}, {.70f, .012f, .016f}},
    {"AC SCHNITZER", {.012f, .012f, .014f}, {.72f, .74f, .78f}},
};
inline std::string_view Strokes(char c) { // pairs of points "xyxy ", x 0-4, y 0-6
    switch (c) {
    case 'A': return "0026 2640 1232";
    case 'B': return "0006 0636 3645 4544 4433 3303 3342 4241 4130 3000";
    case 'C': return "4536 3616 1605 0501 0110 1030 3041";
    case 'E': return "0006 0646 0333 0040";
    case 'H': return "0006 4046 0343";
    case 'I': return "2026";
    case 'K': return "0006 4602 1440";
    case 'L': return "0600 0040";
    case 'M': return "0006 0623 2346 4640";
    case 'N': return "0006 0640 4046";
    case 'O': return "0105 0516 1636 3645 4541 4130 3010 1001";
    case 'P': return "0006 0636 3645 4544 4433 3303";
    case 'R': return "0006 0636 3645 4544 4433 3303 2340";
    case 'S': return "4536 3616 1605 0504 0413 1333 3342 4241 4130 3010 1001";
    case 'T': return "0646 2620";
    case 'Z': return "0646 4600 0040";
    }
    return {};
}
inline void AppendStrip(Shapes& out, const looks::Screen& screen, const Strip& look) {
    const auto& columns = screen.columns;
    if (columns.size() < 2) return;
    // A point of the strip: `x` metres from its middle, `t` from its lower edge (0) to the roof (1), `off` metres out of the glass.
    const float middle = (columns.front()[0][0] + columns.back()[0][0]) / 2, left = columns.front()[0][0], step = (columns.back()[0][0] - left) / float(columns.size() - 1);
    const auto at = [&](float x, float t, float off, const std::array<float, 3>& colour) {
        const float place = std::clamp((middle + x - left) / step, 0.f, float(columns.size() - 1)), row = (1 - std::clamp(t, 0.f, 1.f)) * 2;
        const size_t i = std::min(size_t(place), columns.size() - 2), j = std::min(size_t(row), size_t(1));
        const float u = place - float(i), w = row - float(j);
        const auto& a = columns[i];
        const auto& b = columns[i + 1];
        SceneVertex v{};
        if (screen.near) v.flags = kCarNear | 3u << kNearTierShift;
        std::array<float, 3> across, down;
        for (size_t k = 0; k < 3; k++) {
            const float up = a[j][k] + (b[j][k] - a[j][k]) * u, low = a[j + 1][k] + (b[j + 1][k] - a[j + 1][k]) * u;
            v.pos[k] = up + (low - up) * w, across[k] = b[j][k] - a[j][k], down[k] = low - up, v.color[k] = colour[k];
        }
        std::array<float, 3> n;
        for (size_t k = 0; k < 3; k++) n[k] = across[(k + 1) % 3] * down[(k + 2) % 3] - across[(k + 2) % 3] * down[(k + 1) % 3];
        const float size = std::max(1e-9f, std::hypot(n[0], n[1], n[2])) * (n[2] > 0 ? -1.f : 1.f); // out of the glass is forward
        for (size_t k = 0; k < 3; k++) v.pos[k] += n[k] / size * off;
        return v;
    };
    std::vector<SceneVertex> all;
    const auto quad = [&](const SceneVertex& a, const SceneVertex& b, const SceneVertex& c, const SceneVertex& d) { for (const auto& v : {a, b, c, b, d, c}) all.push_back(v); };
    const float half = (columns.back()[0][0] - left) / 2;
    const int cells = int(columns.size()) - 1;
    for (int i = 0; i < cells; i++) for (int j = 0; j < 2; j++) {
        const float x0 = -half + step * float(i), x1 = x0 + step, t0 = float(j) / 2, t1 = t0 + .5f;
        quad(at(x0, t0, .006f, look.ground), at(x1, t0, .006f, look.ground), at(x0, t1, .006f, look.ground), at(x1, t1, .006f, look.ground));
    }
    // Seen from the front the car's right is on the left. One grid step up is `h` of the strip, about 10 cm high in all.
    const std::string_view name = look.name;
    float unit = .0125f; // metres of a grid step across
    constexpr float kAdvance = 5.6f, kPen = .42f, kShear = .22f, kLow = .21f, kHigh = .79f;
    const float width = float(name.size()) * kAdvance - 1.6f;
    unit = std::min(unit, 1.8f * half / std::max(1.f, width));
    const float rise = (kHigh - kLow) / 6, tall = .105f * rise; // of the strip, and in metres
    for (size_t i = 0; i < name.size(); i++) {
        const std::string_view strokes = Strokes(name[i]);
        for (size_t s = 0; s + 3 < strokes.size(); s += 5) {
            const float ax = float(strokes[s] - '0') * unit, ay = float(strokes[s + 1] - '0') * tall, bx = float(strokes[s + 2] - '0') * unit, by = float(strokes[s + 3] - '0') * tall;
            const float length = std::max(1e-6f, std::hypot(bx - ax, by - ay)), pen = kPen * .0115f, dx = (bx - ax) / length * pen, dy = (by - ay) / length * pen;
            const auto corner = [&](float x, float y) {
                const float along = (float(i) * kAdvance - width / 2) * unit + x + y * kShear;
                return at(-along, kLow + y / .105f, .0085f, look.letters);
            };
            quad(corner(ax - dx - dy, ay - dy + dx), corner(bx + dx - dy, by + dy + dx), corner(ax - dx + dy, ay - dy - dx), corner(bx + dx + dy, by + dy - dx));
        }
    }
    out.day.insert(out.day.end(), all.begin(), all.end()), out.lit.insert(out.lit.end(), all.begin(), all.end());
}

// `styling` = StylingBits of the car's configuration. Empty: nothing of it has a shape on this model.
inline Shapes Build(std::string_view model, uint32_t styling, const looks::Screen& screen) {
    using gt2::styling::Kind;
    Shapes out;
    if (gt2::styling::Fitted(styling, gt2::styling::PartOf(Kind::kAngelEyes))) if (const Lamps* lamps = LampsOf(model)) AppendAngelEyes(out, *lamps);
    if (const int strip = gt2::styling::ValueOf(styling, Kind::kStrip)) AppendStrip(out, screen, kStripLooks[strip]);
    return out;
}
} // namespace gt2view::styling
