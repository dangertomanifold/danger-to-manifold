#pragma once
// Ours: the Styling parts that change a car's own model (gt2formats/styling.h). They are done once, when the car is loaded, and
// cost nothing afterwards: a darker copy of a texture, other vertex colours.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <span>
#include <vector>

#include "gt2export/car_mesh.h"
#include "gt2formats/car_texture.h"
#include "gt2formats/model_set.h"
#include "gt2formats/styling.h"

namespace gt2view::looks {
using gt2::styling::Kind;
using Vec3 = std::array<float, 3>;

inline constexpr std::array<Vec3, 3> kBulb{{{1, 1, 1}, {1.f, .80f, .16f}, {.80f, .92f, 1.f}}};
inline constexpr float kSmoke = .34f, kSmokeLit = .72f; // rear lamps, dark and lit

inline int Value(uint32_t look, Kind kind) { return gt2::styling::ValueOf(look >> gt2::kLookStyling, kind); }

// ---- GT2's own bodies.
inline uint16_t Darker(uint16_t word, float light) { // never the transparent word 0
    if (!word) return word;
    uint16_t out = word & 0x8000;
    for (int k = 0; k < 3; k++) out |= uint16_t(std::lround(float(word >> (5 * k) & 31) * light) << (5 * k));
    return out ? out : 0x0421;
}
// The colours of the rear lamps, by CLUT. Many cars have them in the brake lamps' own CLUTs (14 dark, 15 lit); the others
// among the body's: those are red whatever the car is painted, at its tail, and nothing at the front uses them.
using Entries = std::array<uint16_t, 16>;
inline Entries RearLampEntries(std::span<const gt2::CarMeshVertex> body, const gt2::CarTexture& texture) {
    constexpr int kWidth = gt2::CarTexture::kWidth, kHeight = gt2::CarTexture::kHeight;
    float lo = 1e9f, hi = -1e9f;
    for (const auto& v : body) lo = std::min(lo, v.pos[2]), hi = std::max(hi, v.pos[2]);
    std::array<std::array<std::array<int, 16>, 16>, 2> used{}; // at the tail, at the front
    const float size = hi - lo;
    for (size_t i = 0; i + 2 < body.size(); i += 3) {
        const auto* t = &body[i];
        if (!t->textured || t->lamp || t->carbon || t->rim) continue;
        const float z = (t[0].pos[2] + t[1].pos[2] + t[2].pos[2]) / 3;
        const int end = z > hi - .12f * size ? 0 : z < lo + .3f * size ? 1 : -1;
        if (end < 0) continue;
        const auto [u0, u1] = std::minmax({t[0].texel[0], t[1].texel[0], t[2].texel[0]});
        const auto [v0, v1] = std::minmax({t[0].texel[1], t[1].texel[1], t[2].texel[1]});
        const auto side = [&](int a, int b, float x, float y) { return (t[b].texel[0] - t[a].texel[0]) * (y - t[a].texel[1]) - (t[b].texel[1] - t[a].texel[1]) * (x - t[a].texel[0]); };
        for (int y = std::max(0, int(v0)); y <= std::min(kHeight - 1, int(v1)); y++) for (int x = std::max(0, int(u0)); x <= std::min(kWidth - 1, int(u1)); x++) {
            const float a = side(0, 1, float(x) + .5f, float(y) + .5f), b = side(1, 2, float(x) + .5f, float(y) + .5f), c = side(2, 0, float(x) + .5f, float(y) + .5f);
            if ((a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0)) used[size_t(end)][t->palette & 15][texture.indices[size_t(y * kWidth + x)] & 15]++;
        }
    }
    Entries out{};
    std::array<int, 16> reds{}, fixed{}, all{};
    int tail = 0;
    for (size_t c = 0; c < 16; c++) for (size_t k = 0; k < 16; k++) {
        const int n = used[0][c][k];
        all[c] += n, tail += n;
        if (!n) continue;
        const uint16_t first = texture.paints.front().cluts[c][k];
        if (!std::ranges::all_of(texture.paints, [&](const auto& p) { return p.cluts[c][k] == first; })) continue;
        const int r = first & 31, g = first >> 5 & 31, b = first >> 10 & 31;
        fixed[c] |= 1 << k;
        if (r >= 8 && r > 2 * g && r > 2 * b) reds[c] += n;
    }
    for (size_t c = 0; c < 16; c++) {
        if (reds[c] < 60 || reds[c] * 10 < all[c]) continue;
        if (texture.paints.size() == 1 && (reds[c] * 10 < all[c] * 3 || all[c] * 3 > tail)) continue; // one paint: its colour is as fixed as the lamps'
        const bool mostly = reds[c] * 4 > all[c]; // the lamps' own: their orange and white too
        for (size_t k = 0; k < 16; k++) {
            const uint16_t w = texture.paints.front().cluts[c][k];
            const int r = w & 31, g = w >> 5 & 31, b = w >> 10 & 31;
            if (fixed[c] >> k & 1 && (mostly || (r >= 8 && r > 2 * g && r > 2 * b)) && used[1][c][k] * 8 < used[0][c][k]) out[c] |= uint16_t(1 << k);
        }
    }
    return out;
}
// The colours of the car as it is shown: film on the rear lamps (CLUT 14 dark, 15 lit).
inline gt2::CarTexture Shown(gt2::CarTexture texture, uint32_t look, const Entries& lamps) {
    if (Value(look, Kind::kRearLamps))
        for (auto& paint : texture.paints) for (size_t k = 0; k < 16; k++)
            for (size_t c = 0; c < 16; c++)
                if (c >= 14 || lamps[c] >> k & 1) paint.cluts[c][k] = Darker(paint.cluts[c][k], c == 15 ? kSmokeLit : kSmoke);
    return texture;
}

// ---- GT4's bodies and our own.
struct Extent { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; };
inline Extent ExtentOf(const gt2::GltfMesh& mesh) {
    Extent e;
    for (const auto& p : mesh.primitives) for (const auto& v : p.vertices) for (size_t k = 0; k < 3; k++) e.lo[k] = std::min(e.lo[k], v.position[k]), e.hi[k] = std::max(e.hi[k], v.position[k]);
    return e;
}
// Changes the model and says which parts it can take.
inline uint32_t Apply(gt2::ModelSetCar& car, uint32_t look) {
    using gt2::styling::Bit;
    uint32_t kinds = 0;
    const Extent e = ExtentOf(car.exterior);
    // A material once more, changed by `f(material)`; `tag` tells its variants apart. The paints' own rows follow.
    std::map<std::pair<int, int>, int> variants;
    const auto variant = [&](int material, int tag, const Vec3& light, auto&& f) {
        const auto [it, added] = variants.try_emplace({material, tag}, int(car.nativeMaterials.size()));
        if (!added) return it->second;
        const auto dim = [&](std::array<float, 17>& row) { for (const size_t part : {0u, 4u, 8u}) for (size_t k = 0; k < 3; k++) row[part + k] *= light[k]; }; // ambient, diffuse, specular
        gt2::GltfMaterial m = car.nativeMaterials[size_t(material)];
        dim(m.nativeGt4Values), f(m);
        car.nativeMaterials.push_back(m);
        for (auto& paint : car.nativePaintMaterials) paint.push_back(paint[size_t(material)]), dim(paint.back());
        for (gt2::GltfMesh* mesh : {&car.exterior, &car.cockpit, &car.lamps, &car.reflections, &car.attachments}) if (!mesh->materials.empty()) mesh->materials.push_back(m);
        return it->second;
    };
    // Every primitive of a mesh in up to three pieces: `where(p, m, i)` is the piece of its triangle, `make(material, piece)` that piece's material.
    const auto split = [&](gt2::GltfMesh& mesh, auto&& where, auto&& make) {
        std::vector<gt2::GltfPrimitive> all;
        for (auto& p : mesh.primitives) {
            std::array<std::vector<uint32_t>, 3> pieces;
            if (p.material >= 0) for (size_t i = 0; i + 2 < p.indices.size(); i += 3) {
                auto& to = pieces[size_t(where(p, car.nativeMaterials[size_t(p.material)], i))];
                to.insert(to.end(), p.indices.begin() + ptrdiff_t(i), p.indices.begin() + ptrdiff_t(i) + 3);
            }
            for (int n = 1; n < 3; n++) if (!pieces[size_t(n)].empty()) {
                const int material = make(p.material, n);
                if (material < 0) { pieces[0].insert(pieces[0].end(), pieces[size_t(n)].begin(), pieces[size_t(n)].end()); continue; }
                gt2::GltfPrimitive q = p;
                q.indices = std::move(pieces[size_t(n)]), q.material = material;
                all.push_back(std::move(q));
            }
            if (p.material >= 0) p.indices = std::move(pieces[0]);
            if (!p.indices.empty()) all.push_back(std::move(p));
        }
        mesh.primitives = std::move(all);
    };
    if (car.nativeMaterials.empty()) return kinds;

    // The lamps, darker behind a film, in the colour of their bulbs at the front: the lit pictures alone, so neither
    // the glass over them nor an indicator beside them takes it.
    const bool smoke = Value(look, Kind::kRearLamps) != 0;
    const size_t bulb = size_t(std::min(Value(look, Kind::kLampColour), 2));
    const float back = e.lo[2] + .75f * (e.hi[2] - e.lo[2]), front = e.lo[2] + .25f * (e.hi[2] - e.lo[2]);
    const auto lamps = [&](const gt2::GltfPrimitive& p, const gt2::GltfMaterial& m, size_t i) { // 1 = at the tail, 2 = at the front
        if (m.reflection || (!m.lampStates && !m.name.starts_with("lamp"))) return 0;
        const float z = (p.vertices[p.indices[i]].position[2] + p.vertices[p.indices[i + 1]].position[2] + p.vertices[p.indices[i + 2]].position[2]) / 3;
        const int place = z > back ? 1 : z < front ? 2 : 0;
        if (place) kinds |= Bit(place == 1 ? Kind::kRearLamps : Kind::kLampColour);
        return place;
    };
    for (gt2::GltfMesh* mesh : {&car.exterior, &car.lamps}) split(*mesh, lamps, [&](int material, int place) {
        const auto& m = car.nativeMaterials[size_t(material)];
        if (place == 1 && !smoke) return -1;
        if (place == 2 && (!bulb || !m.lampStates || (m.lampStates & 1))) return -1;
        const float dark = !m.lampStates || (m.lampStates & 1) ? kSmoke : kSmokeLit;
        return variant(material, place, place == 1 ? Vec3{dark, dark, dark} : kBulb[bulb], [](auto&) {});
    });

    return kinds;
}
} // namespace gt2view::looks
