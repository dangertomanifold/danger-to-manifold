#pragma once
// Ours: the Styling parts that change a car's own model (gt2formats/styling.h). They are done once, when the car is loaded, and
// cost nothing afterwards: triangles left out, a darker copy of a texture, other vertex colours.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <vector>

#include "gt2export/car_mesh.h"
#include "gt2formats/car_texture.h"
#include "gt2formats/loose_parts.h"
#include "gt2formats/model_set.h"
#include "gt2formats/styling.h"
#include "gt2view/cockpit_body.h"

namespace gt2view::looks {
using gt2::styling::Kind;
using Vec3 = std::array<float, 3>;

inline constexpr std::array<Vec3, 3> kBulb{{{1, 1, 1}, {1.f, .80f, .16f}, {.80f, .92f, 1.f}}};
inline constexpr float kSmoke = .34f, kSmokeLit = .72f; // rear lamps, dark and lit

inline int Value(uint32_t look, Kind kind) { return gt2::styling::ValueOf(look >> gt2::kLookStyling, kind); }
inline constexpr std::array<std::pair<Kind, gt2::loose::Kind>, 2> kLoose{{
    {Kind::kSpoiler, gt2::loose::Kind::kSpoiler}, {Kind::kRails, gt2::loose::Kind::kRails}}};
inline bool Off(uint32_t look, Kind kind) { return Value(look, kind) == 1; } // a spoiler's place has other values too

// ---- The windscreen, for the strip along its top. Every column: the strip's edge towards the roof, its middle and its lower edge.
struct Screen {
    std::vector<std::array<Vec3, 3>> columns;
    bool near = false; // GT2's own body: its depth is nudged by tiers (scene.vert), the strip's too
};
struct Pane { std::array<Vec3, 3> at; std::array<std::array<float, 2>, 3> uv; int tag; };

// `clear(pane, u, v)`: glass there, not a frame painted on it.
template <class Clear>
Screen FindScreen(std::span<const Pane> panes, const Vec3& lo, const Vec3& hi, Clear clear) {
    constexpr int kColumns = 25;
    constexpr float kStep = .003f, kBand = .105f;
    std::vector<Pane> front;
    for (const Pane& p : panes) {
        Vec3 e{}, f{}, n{};
        for (size_t k = 0; k < 3; k++) e[k] = p.at[1][k] - p.at[0][k], f[k] = p.at[2][k] - p.at[0][k];
        for (size_t k = 0; k < 3; k++) n[k] = e[(k + 1) % 3] * f[(k + 2) % 3] - e[(k + 2) % 3] * f[(k + 1) % 3];
        const float size = std::hypot(n[0], n[1], n[2]);
        const float middle = (p.at[0][2] + p.at[1][2] + p.at[2][2]) / 3, top = std::max({p.at[0][1], p.at[1][1], p.at[2][1]});
        if (size < 1e-7f || std::abs(n[0]) > .62f * size || std::abs(n[2]) < .22f * size || (n[1] < 0) != (n[2] > 0)) continue; // it leans back: up is forward
        if (middle > lo[2] + .56f * (hi[2] - lo[2]) || top < lo[1] + .6f * (hi[1] - lo[1])) continue;
        front.push_back(p);
    }
    const auto at = [&](float x, float y, bool& glass) { // the foremost surface there
        float best = 1e9f;
        glass = false;
        for (const Pane& p : front) {
            const auto& [a, b, c] = p.at;
            const float d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
            if (std::abs(d) < 1e-9f) continue;
            const float u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d, v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d, w = 1 - u - v;
            if (u < -1e-3f || v < -1e-3f || w < -1e-3f) continue;
            const float z = u * a[2] + v * b[2] + w * c[2];
            if (z < best) best = z, glass = clear(p, u * p.uv[0][0] + v * p.uv[1][0] + w * p.uv[2][0], u * p.uv[0][1] + v * p.uv[1][1] + w * p.uv[2][1]);
        }
        return best;
    };
    const float centre = (lo[0] + hi[0]) / 2, half = (hi[0] - lo[0]) / 2, low = lo[1] + .5f * (hi[1] - lo[1]);
    const auto topAt = [&](float x) { // where the glass begins under the roof; 0 = none
        for (float y = hi[1]; y > low; y -= kStep) {
            bool here = false, below = false;
            if (at(x, y, here) < 1e8f && here && (at(x, y - .02f, below), below)) return y;
        }
        return 0.f;
    };
    // The top edge as a parabola over the width, through what the columns found.
    float reach = 0;
    std::vector<std::array<float, 2>> tops;
    for (int i = 0; i <= 40; i++) {
        const float x = half * .92f * float(i) / 40, l = topAt(centre - x), r = topAt(centre + x);
        if (!l || !r || (!tops.empty() && tops.back()[1] - (l + r) / 2 > .4f * half * .92f / 40)) break; // there the pillar begins
        reach = x, tops.push_back({x, (l + r) / 2});
    }
    if (reach < .32f) return {};
    double s2 = 0, s4 = 0, t0 = 0, t2 = 0;
    for (const auto& [x, y] : tops) s2 += double(x) * x, s4 += double(x) * x * x * x, t0 += y, t2 += double(y) * x * x;
    const double n = double(tops.size()), det = n * s4 - s2 * s2;
    if (std::abs(det) < 1e-12) return {};
    const float curve = float((n * t2 - s2 * t0) / det), bend = std::min(curve, 0.f), high = float(curve > 0 ? t0 / n : (t0 * s4 - t2 * s2) / det);
    Screen out;
    std::vector<bool> found;
    for (int i = 0; i < kColumns; i++) {
        const float along = float(i) / (kColumns - 1) * 2 - 1, x = along * reach;
        std::array<Vec3, 3> column{};
        bool glass = false;
        float y = std::min(high + bend * x * x, hi[1]), z = at(centre + x, y, glass), length = 0;
        for (int tries = 0; z > 1e8f && tries < 12; tries++) y -= kStep, z = at(centre + x, y, glass);
        column[0] = {centre + x, y, z};
        for (int row = 1; row < 3 && z < 1e8f; row++) {
            while (length < kBand * float(row) / 2) {
                const float next = at(centre + x, y - kStep, glass);
                if (next > 1e8f) { z = next; break; }
                length += std::hypot(kStep, next - z), y -= kStep, z = next;
            }
            column[size_t(row)] = {centre + x, y, z};
        }
        out.columns.push_back(column), found.push_back(z < 1e8f);
    }
    // The mirror's foot may leave a hole in the glass: bridged, when it is a small one.
    for (int i = 0; i < kColumns; i++) if (!found[size_t(i)]) {
        int l = i, r = i;
        while (l >= 0 && !found[size_t(l)]) l--;
        while (r < kColumns && !found[size_t(r)]) r++;
        if (l < 0 || r >= kColumns || r - l > 6) return {};
        const float t = float(i - l) / float(r - l);
        for (size_t row = 0; row < 3; row++) for (size_t k = 0; k < 3; k++) out.columns[size_t(i)][row][k] = out.columns[size_t(l)][row][k] * (1 - t) + out.columns[size_t(r)][row][k] * t;
    }
    return out;
}

// ---- GT2's own bodies.
inline std::vector<gt2::loose::Triangle> TrianglesOf(const gt2::CarModel& model, std::vector<uint32_t>& polygon) {
    std::vector<gt2::loose::Triangle> out;
    const gt2::CarLod& lod = model.lods.front();
    const float unit = float(gt2::CarBodyMetresPerUnit(lod));
    for (size_t i = 0; i < lod.polygons.size(); i++)
        for (int j = 1; j < (lod.polygons[i].IsQuad() ? 3 : 2); j++) {
            gt2::loose::Triangle t;
            for (size_t k = 0; k < 3; k++) {
                const uint8_t v = lod.polygons[i].vertex[k ? size_t(j) + k - 1 : 0];
                const auto& p = lod.vertices.at(v);
                t.at[k] = {float(p.x) * unit, float(p.y) * unit, float(p.z) * unit}, t.vertex[k] = v;
            }
            out.push_back(t), polygon.push_back(uint32_t(i));
        }
    return out;
}
// Which loose parts the model has, and `look`'s are taken off it. `study`: look for all of them.
inline uint32_t TakeOff(gt2::CarModel& model, uint32_t look, bool study) {
    std::vector<uint32_t> polygon;
    std::vector<gt2::loose::Triangle> triangles;
    std::optional<gt2::loose::Body> body;
    std::set<uint32_t> gone;
    uint32_t kinds = 0;
    for (const auto& [kind, piece] : kLoose) {
        if (!study && !Off(look, kind)) continue;
        if (!body) triangles = TrianglesOf(model, polygon), body.emplace(triangles);
        const auto found = gt2::loose::Find(*body, piece, true);
        if (!found.empty()) kinds |= gt2::styling::Bit(kind);
        if (Off(look, kind)) for (const uint32_t t : found) gone.insert(polygon[t]);
    }
    if (!gone.empty()) {
        auto& all = model.lods.front().polygons;
        std::vector<gt2::CarPolygon> kept;
        for (size_t i = 0; i < all.size(); i++) if (!gone.contains(uint32_t(i))) kept.push_back(all[i]);
        all = std::move(kept);
    }
    return kinds;
}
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
inline Screen ScreenOf(std::span<const gt2::CarMeshVertex> body, const gt2::CarTexture& texture) {
    std::vector<Pane> panes;
    const auto masks = CockpitGlassMasks(texture);
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i + 2 < body.size(); i += 3) {
        if (body[i].lamp) continue;
        Pane p{};
        for (size_t v = 0; v < 3; v++) for (size_t k = 0; k < 3; k++) {
            p.at[v][k] = body[i + v].pos[k], lo[k] = std::min(lo[k], p.at[v][k]), hi[k] = std::max(hi[k], p.at[v][k]);
            if (k < 2) p.uv[v][k] = body[i + v].texel[k];
        }
        p.tag = body[i].textured ? body[i].palette & 15 : -1;
        panes.push_back(p);
    }
    Screen out = FindScreen(panes, lo, hi, [&](const Pane& p, float u, float v) {
        if (p.tag < 0) return false;
        const size_t x = size_t(std::clamp(int(u), 0, gt2::CarTexture::kWidth - 1)), y = size_t(std::clamp(int(v), 0, gt2::CarTexture::kHeight - 1));
        return (masks[size_t(p.tag)] >> texture.indices[y * gt2::CarTexture::kWidth + x] & 1) != 0;
    });
    out.near = true;
    return out;
}

// ---- GT4's bodies and our own.
struct Extent { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; };
inline Extent ExtentOf(const gt2::GltfMesh& mesh) {
    Extent e;
    for (const auto& p : mesh.primitives) for (const auto& v : p.vertices) for (size_t k = 0; k < 3; k++) e.lo[k] = std::min(e.lo[k], v.position[k]), e.hi[k] = std::max(e.hi[k], v.position[k]);
    return e;
}
inline bool Glass(const gt2::GltfMaterial& m) { return m.alphaBlend && !m.reflection && m.nativeGt4Type != 2 && !m.lampStates && m.nativeDepthWrite; }
// A triangle of glass: of the cabin's windows, the windscreen or a headlamp's cover.
enum class Place { kWindow, kScreen, kFrontLamp, kOther };
inline Place PlaceOf(const gt2::GltfPrimitive& p, size_t i, const Extent& e) {
    Vec3 mid{}, a{}, b{}, n{};
    float top = -1e9f;
    for (size_t v = 0; v < 3; v++) for (size_t k = 0; k < 3; k++) {
        const auto& at = p.vertices[p.indices[i + v]].position;
        mid[k] += at[k] / 3, top = k == 1 ? std::max(top, at[1]) : top;
        if (v == 1) a[k] = at[k] - p.vertices[p.indices[i]].position[k];
        if (v == 2) b[k] = at[k] - p.vertices[p.indices[i]].position[k];
    }
    for (size_t k = 0; k < 3; k++) n[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
    const float size = std::max(1e-9f, std::hypot(n[0], n[1], n[2])), length = e.hi[2] - e.lo[2], height = (mid[1] - e.lo[1]) / (e.hi[1] - e.lo[1]);
    if (mid[2] < e.lo[2] + .2f * length && height < .62f) return Place::kFrontLamp;
    if (top < e.lo[1] + .6f * (e.hi[1] - e.lo[1]) || mid[2] < e.lo[2] + .15f * length || mid[2] > e.lo[2] + .97f * length) return Place::kOther;
    return mid[2] < e.lo[2] + .56f * length && std::abs(n[0]) < .62f * size && std::abs(n[2]) > .22f * size && (n[1] < 0) == (n[2] > 0) ? Place::kScreen : Place::kWindow;
}

struct Found { uint32_t kinds = 0; Screen screen; };
inline Found Apply(gt2::ModelSetCar& car, uint32_t look, bool study) {
    using gt2::styling::Bit;
    Found out;
    const Extent e = ExtentOf(car.exterior);
    const auto each = [&](const gt2::GltfMesh& mesh, auto&& f) {
        for (const auto& p : mesh.primitives) if (p.material >= 0) for (size_t i = 0; i + 2 < p.indices.size(); i += 3) f(p, mesh.materials[size_t(p.material)], i);
    };
    // What comes off, in every mesh: the exterior, its reflections and the lamp in a spoiler share their corners.
    std::set<std::array<int, 3>> gone;
    const auto key = [](const Vec3& p) { return std::array<int, 3>{int(std::lround(p[0] / .004f)), int(std::lround(p[1] / .004f)), int(std::lround(p[2] / .004f))}; };
    if (study || Off(look, Kind::kSpoiler) || Off(look, Kind::kRails)) {
        std::vector<gt2::loose::Triangle> triangles;
        for (const gt2::GltfMesh* mesh : {&car.exterior, &car.lamps}) each(*mesh, [&](const auto& p, const gt2::GltfMaterial& m, size_t i) {
            gt2::loose::Triangle t;
            for (size_t v = 0; v < 3; v++) t.at[v] = p.vertices[p.indices[i + v]].position;
            t.glass = m.alphaBlend;
            triangles.push_back(t);
        });
        const gt2::loose::Body body(triangles);
        for (const auto& [kind, piece] : kLoose) {
            if (!study && !Off(look, kind)) continue;
            const auto found = gt2::loose::Find(body, piece, false);
            if (!found.empty()) out.kinds |= Bit(kind);
            if (Off(look, kind)) for (const uint32_t t : found) for (const Vec3& p : triangles[t].at) gone.insert(key(p));
        }
    }
    if (!gone.empty())
        for (gt2::GltfMesh* mesh : {&car.exterior, &car.reflections, &car.lamps, &car.cockpit}) {
            for (auto& p : mesh->primitives) {
                std::vector<uint32_t> kept;
                for (size_t i = 0; i + 2 < p.indices.size(); i += 3) {
                    bool all = true;
                    for (size_t v = 0; v < 3; v++) all = all && gone.contains(key(p.vertices[p.indices[i + v]].position));
                    if (!all) kept.insert(kept.end(), p.indices.begin() + ptrdiff_t(i), p.indices.begin() + ptrdiff_t(i) + 3);
                }
                p.indices = std::move(kept);
            }
            std::erase_if(mesh->primitives, [](const auto& p) { return p.indices.empty(); });
        }

    std::vector<Pane> panes;
    each(car.exterior, [&](const auto& p, const gt2::GltfMaterial& m, size_t i) {
        if (!Glass(m)) return;
        const Place place = PlaceOf(p, i, e);
        if (place != Place::kScreen) return;
        Pane pane{};
        for (size_t v = 0; v < 3; v++) pane.at[v] = p.vertices[p.indices[i + v]].position;
        panes.push_back(pane);
    });
    out.screen = FindScreen(panes, e.lo, e.hi, [](const Pane&, float, float) { return true; });
    if (!out.screen.columns.empty()) out.kinds |= Bit(Kind::kStrip);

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
    if (car.nativeMaterials.empty()) return out;

    // The lamps, darker behind a film, in the colour of their bulbs at the front: the lit pictures alone, so neither
    // the glass over them nor an indicator beside them takes it.
    const bool smoke = Value(look, Kind::kRearLamps) != 0;
    const size_t bulb = size_t(std::min(Value(look, Kind::kLampColour), 2));
    const float back = e.lo[2] + .75f * (e.hi[2] - e.lo[2]), front = e.lo[2] + .25f * (e.hi[2] - e.lo[2]);
    const auto lamps = [&](const gt2::GltfPrimitive& p, const gt2::GltfMaterial& m, size_t i) { // 1 = at the tail, 2 = at the front
        if (m.reflection || (!m.lampStates && !m.name.starts_with("lamp"))) return 0;
        const float z = (p.vertices[p.indices[i]].position[2] + p.vertices[p.indices[i + 1]].position[2] + p.vertices[p.indices[i + 2]].position[2]) / 3;
        const int place = z > back ? 1 : z < front ? 2 : 0;
        if (place) out.kinds |= Bit(place == 1 ? Kind::kRearLamps : Kind::kLampColour);
        return place;
    };
    for (gt2::GltfMesh* mesh : {&car.exterior, &car.lamps}) split(*mesh, lamps, [&](int material, int place) {
        const auto& m = car.nativeMaterials[size_t(material)];
        if (place == 1 && !smoke) return -1;
        if (place == 2 && (!bulb || !m.lampStates || (m.lampStates & 1))) return -1;
        const float dark = !m.lampStates || (m.lampStates & 1) ? kSmoke : kSmokeLit;
        return variant(material, place, place == 1 ? Vec3{dark, dark, dark} : kBulb[bulb], [](auto&) {});
    });

    return out;
}
} // namespace gt2view::looks
