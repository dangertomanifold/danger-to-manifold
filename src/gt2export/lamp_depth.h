#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "gt2export/smooth_car.h"

// Ours: lamps with depth for a restored disc car. The tool (lamps.py) cuts the lamps out of the body's finer texture and draws a reflector
// for each, as a mesh over the body's own texture: "GLP1", u16 width, height, vertices, lamps; per lamp u16 triangles, vertices; per vertex
// u16 u, v on the body (1/128 texel), depth (1/20 mm), u, v in the lamps' picture (1/64); u16 triangle corners; the picture as RGBA.
// Here every lamp is laid behind the rounded surface, once for each side of the car that shows it.
namespace gt2::lamps {
struct Vertex { float u, v, depth, s, t; };
struct Lamp { size_t firstTriangle, triangles, firstVertex, vertices; };
struct File {
    uint32_t width = 0, height = 0;
    std::vector<Vertex> vertices;
    std::vector<Lamp> lamps;
    std::vector<uint16_t> corners;
    std::vector<uint32_t> texels;
};

inline File Parse(const std::vector<uint8_t>& b) {
    size_t at = 4;
    const auto u16 = [&] { if (at + 2 > b.size()) throw std::runtime_error("lamps: truncated"); const uint32_t v = b[at] | uint32_t(b[at + 1]) << 8; at += 2; return v; };
    if (b.size() < 12 || std::memcmp(b.data(), "GLP1", 4) != 0) throw std::runtime_error("lamps: bad magic");
    File f;
    f.width = u16(), f.height = u16();
    const size_t vertices = u16(), lamps = u16();
    size_t triangle = 0, vertex = 0;
    for (size_t i = 0; i < lamps; i++) {
        const size_t t = u16(), v = u16();
        f.lamps.push_back({triangle, t, vertex, v}), triangle += t, vertex += v;
    }
    if (vertex != vertices || b.size() != at + vertices * 10 + triangle * 6 + size_t(f.width) * f.height * 4) throw std::runtime_error("lamps: bad size");
    for (size_t i = 0; i < vertices; i++) {
        const float u = float(u16()) / 128, v = float(u16()) / 128, depth = float(u16()) / 20000, s = float(u16()) / 64, t = float(u16()) / 64;
        f.vertices.push_back({u, v, depth, s, t});
    }
    for (size_t i = 0; i < triangle * 3; i++) {
        f.corners.push_back(uint16_t(u16()));
        if (f.corners.back() >= vertices) throw std::runtime_error("lamps: bad corner");
    }
    f.texels.resize(size_t(f.width) * f.height);
    std::memcpy(f.texels.data(), b.data() + at, f.texels.size() * 4);
    return f;
}

using V = std::array<float, 3>;

// Many lamps are pictures of their own a few millimetres over a panel, and that panel would show through the hole: it is cut out along the
// lamp's outline (its convex hull). `ring` = the outline on the surface, `skin` = its whole surface, `own` = the polygons with the lamp's
// picture. Returns whether there was such a panel. Both triangles of a
// quad keep the same number of corners, as car_mesh.cpp and the reflection count on.
inline bool CutPanels(smooth::Surface& surface, const CarLod& lod, const std::vector<V>& ring, const std::vector<V>& skin, V n, const std::vector<uint8_t>& own) {
    const auto dot = [](const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto cross = [](const V& a, const V& b) { return V{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
    const auto unit = [&](V a) { const float l = std::max(1e-9f, std::sqrt(dot(a, a))); for (float& x : a) x /= l; return a; };
    if (ring.size() < 3) return false;
    n = unit(n);
    const V right = unit(cross(std::abs(n[1]) < .9f ? V{0, 1, 0} : V{1, 0, 0}, n)), up = cross(n, right);
    using P = std::array<float, 2>;
    const auto flat = [&](const V& p) { return P{dot(p, right), dot(p, up)}; };
    const auto turn = [](const P& a, const P& b, const P& c) { return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); };
    std::vector<P> points, hull;
    for (const V& p : ring) points.push_back(flat(p));
    std::sort(points.begin(), points.end());
    for (int pass = 0; pass < 2; pass++) { // lower, then upper chain
        const size_t start = hull.size();
        for (const P& p : points) {
            while (hull.size() >= start + 2 && turn(hull[hull.size() - 2], hull.back(), p) <= 1e-7f) hull.pop_back();
            hull.push_back(p);
        }
        hull.pop_back();
        std::reverse(points.begin(), points.end());
    }
    if (hull.size() < 3) return false;
    // How far a panel lies from the lamp, measured where the lamp is nearest: lamps go round the car's corners.
    const auto above = [&](const V& p) {
        float best = 1e9f, away = 0;
        for (const V& q : skin) {
            const V d{p[0] - q[0], p[1] - q[1], p[2] - q[2]};
            const float up2 = dot(d, n), side = dot(d, d) - up2 * up2;
            if (side < best) best = side, away = up2;
        }
        return away;
    };
    bool any = false;
    P centre{};
    for (const P& p : hull) centre[0] += p[0] / float(hull.size()), centre[1] += p[1] / float(hull.size());
    for (P& p : hull) { // 2 mm inside: a panel that only meets the lamp at its edge stays whole
        const float d = std::hypot(p[0] - centre[0], p[1] - centre[1]), k = d > .004f ? (d - .002f) / d : 1;
        for (size_t a = 0; a < 2; a++) p[a] = centre[a] + (p[a] - centre[a]) * k;
    }
    const auto between = [](const smooth::Corner& a, const smooth::Corner& b, float t) {
        smooth::Corner c;
        for (size_t k = 0; k < 3; k++) c.pos[k] = a.pos[k] + (b.pos[k] - a.pos[k]) * t, c.normal[k] = a.normal[k] + (b.normal[k] - a.normal[k]) * t, c.weight[k] = a.weight[k] + (b.weight[k] - a.weight[k]) * t;
        for (size_t k = 0; k < 2; k++) c.texel[k] = a.texel[k] + (b.texel[k] - a.texel[k]) * t;
        return c;
    };
    for (size_t p = 0; p < surface.size(); p++) {
        if (own[p] || surface[p].empty()) continue;
        const size_t halves = lod.polygons[p].IsQuad() ? 2 : 1, each = surface[p].size() / halves;
        std::array<std::vector<smooth::Corner>, 2> kept;
        bool cut = false;
        for (size_t t = 0; t < surface[p].size(); t += 3) {
            std::vector<smooth::Corner> rest(surface[p].begin() + ptrdiff_t(t), surface[p].begin() + ptrdiff_t(t) + 3);
            auto& out = kept[t / each];
            const auto fan = [&](const std::vector<smooth::Corner>& q) { for (size_t k = 2; k < q.size(); k++) out.push_back(q[0]), out.push_back(q[k - 1]), out.push_back(q[k]); };
            V e{}, f{};
            V middle{};
            for (size_t a = 0; a < 3; a++) e[a] = rest[1].pos[a] - rest[0].pos[a], f[a] = rest[2].pos[a] - rest[0].pos[a];
            for (const auto& c : rest) for (size_t a = 0; a < 3; a++) middle[a] += c.pos[a] / 3;
            const float away = above(middle);
            const V face = unit(cross(e, f));
            std::vector<std::vector<smooth::Corner>> outside;
            if (std::abs(dot(face, n)) > .4f && away < .03f && away > -.08f)
                for (size_t h = 0; h < hull.size() && rest.size() > 2; h++) {
                    std::vector<smooth::Corner> in, off;
                    for (size_t k = 0; k < rest.size(); k++) {
                        const auto &a = rest[k], &b = rest[(k + 1) % rest.size()];
                        const float da = turn(hull[h], hull[(h + 1) % hull.size()], flat(a.pos)), db = turn(hull[h], hull[(h + 1) % hull.size()], flat(b.pos));
                        (da >= 0 ? in : off).push_back(a);
                        if ((da >= 0) != (db >= 0)) in.push_back(between(a, b, da / (da - db))), off.push_back(in.back());
                    }
                    if (off.size() > 2) outside.push_back(std::move(off));
                    rest = std::move(in);
                }
            else { fan(rest); continue; }
            if (rest.size() < 3) { out.insert(out.end(), surface[p].begin() + ptrdiff_t(t), surface[p].begin() + ptrdiff_t(t) + 3); continue; } // beside the lamp
            cut = true;
            for (const auto& q : outside) fan(q);
        }
        if (!cut) continue;
        const size_t most = std::max<size_t>(3, std::max(kept[0].size(), kept[1].size()));
        const smooth::Corner filler = surface[p].front();
        std::vector<smooth::Corner> done;
        for (size_t h = 0; h < halves; h++) kept[h].resize(most, filler), done.insert(done.end(), kept[h].begin(), kept[h].end());
        surface[p] = std::move(done);
        any = true;
    }
    return any;
}

// The triangles behind the surface; `glass` gets the polygons that lie over a lamp, 2 = a picture over a panel. Panels under the lamps are cut out of `surface`.
inline std::vector<CarMeshVertex> Build(const File& f, const CarLod& lod, smooth::Surface& surface, std::vector<uint8_t>& glass) {
    struct Piece { std::array<const smooth::Corner*, 3> c; size_t polygon; float det; };
    std::vector<CarMeshVertex> out;
    glass.assign(lod.polygons.size(), 0);
    struct Hole { std::vector<V> ring, skin; V normal{}; std::vector<uint8_t> own; };
    std::vector<Hole> holes;
    for (const Lamp& lamp : f.lamps) {
        float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
        for (size_t i = 0; i < lamp.vertices; i++) {
            const Vertex& v = f.vertices[lamp.firstVertex + i];
            u0 = std::min(u0, v.u), u1 = std::max(u1, v.u), v0 = std::min(v0, v.v), v1 = std::max(v1, v.v);
        }
        for (const int side : {-1, 1}) {
            std::vector<Piece> pieces;
            for (size_t p = 0; p < surface.size(); p++) {
                if (!lod.polygons[p].IsTextured() || lod.polygons[p].palette == 0) continue;
                float x = 0;
                for (const auto& c : surface[p]) x += c.pos[0];
                if (x * float(side) <= 0) continue;
                for (size_t t = 0; t + 2 < surface[p].size(); t += 3) {
                    const smooth::Corner *a = &surface[p][t], *b = a + 1, *c = a + 2;
                    const auto [lu, hu] = std::minmax({a->texel[0], b->texel[0], c->texel[0]});
                    const auto [lv, hv] = std::minmax({a->texel[1], b->texel[1], c->texel[1]});
                    if (hu < u0 || lu > u1 || hv < v0 || lv > v1) continue;
                    const float det = (b->texel[0] - a->texel[0]) * (c->texel[1] - a->texel[1]) - (c->texel[0] - a->texel[0]) * (b->texel[1] - a->texel[1]);
                    if (std::abs(det) > 1e-4f) pieces.push_back({{a, b, c}, p, det});
                }
            }
            if (pieces.empty()) continue;
            std::vector<V> laid(lamp.vertices);
            Hole hole;
            hole.own.assign(lod.polygons.size(), 0);
            for (const Piece& q : pieces) hole.own[q.polygon] = 1;
            for (size_t i = 0; i < lamp.vertices; i++) {
                const Vertex& v = f.vertices[lamp.firstVertex + i];
                // The piece of the surface under this texel, or the nearest point of one: a lamp ends where the body's picture ends.
                float best = 1e9f;
                std::array<float, 3> weight{};
                const Piece* piece = nullptr;
                for (const Piece& q : pieces) {
                    const auto &a = q.c[0]->texel, &b = q.c[1]->texel, &c = q.c[2]->texel;
                    std::array<float, 3> w{};
                    w[1] = ((v.u - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (v.v - a[1])) / q.det;
                    w[2] = ((b[0] - a[0]) * (v.v - a[1]) - (v.u - a[0]) * (b[1] - a[1])) / q.det;
                    w[0] = 1 - w[1] - w[2];
                    float away = 0;
                    if (w[0] < 0 || w[1] < 0 || w[2] < 0) {
                        away = 1e9f;
                        std::array<float, 3> nearest{};
                        for (size_t k = 0; k < 3; k++) {
                            const auto &s = q.c[k]->texel, &e = q.c[(k + 1) % 3]->texel;
                            const float du = e[0] - s[0], dv = e[1] - s[1];
                            const float along = std::clamp(((v.u - s[0]) * du + (v.v - s[1]) * dv) / std::max(1e-9f, du * du + dv * dv), 0.f, 1.f);
                            const float d = std::hypot(v.u - s[0] - along * du, v.v - s[1] - along * dv);
                            if (d < away) away = d, nearest = {}, nearest[k] = 1 - along, nearest[(k + 1) % 3] = along;
                        }
                        w = nearest;
                    }
                    if (away < best) best = away, weight = w, piece = &q;
                    if (best == 0) break;
                }
                V pos{}, n{};
                for (size_t k = 0; k < 3; k++)
                    for (size_t a = 0; a < 3; a++) pos[a] += piece->c[k]->pos[a] * weight[k], n[a] += piece->c[k]->normal[a] * weight[k];
                const float length = std::max(1e-6f, std::hypot(n[0], n[1], n[2])), outwards = n[0] * pos[0] + n[1] * (pos[1] - .6f) + n[2] * pos[2] < 0 ? -1.f : 1.f;
                for (size_t a = 0; a < 3; a++) laid[i][a] = pos[a] - n[a] / length * outwards * v.depth;
                for (size_t a = 0; a < 3; a++) hole.normal[a] += n[a] / length * outwards;
                hole.skin.push_back(pos);
                if (v.depth < .002f) hole.ring.push_back(pos);
                if (best == 0) glass[piece->polygon] = 1;
            }
            holes.push_back(std::move(hole));
            for (size_t k = 0; k < lamp.triangles * 3; k++) {
                const size_t i = f.corners[lamp.firstTriangle * 3 + k];
                CarMeshVertex v;
                std::copy(laid[i - lamp.firstVertex].begin(), laid[i - lamp.firstVertex].end(), v.pos);
                v.texel[0] = f.vertices[i].s, v.texel[1] = f.vertices[i].t;
                for (float& c : v.color) c = 1;
                v.textured = v.rawTexture = v.lamp = true;
                out.push_back(v);
            }
        }
    }
    for (const Hole& h : holes) if (CutPanels(surface, lod, h.ring, h.skin, h.normal, h.own))
        for (size_t p = 0; p < glass.size(); p++) if (glass[p] && h.own[p]) glass[p] = 2;
    return out;
}
} // namespace gt2::lamps
