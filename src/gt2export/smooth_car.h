#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

#include "gt2export/car_mesh.h"
#include "gt2formats/car_model.h"

// Ours: a finer surface for a disc body. Every triangle of LOD 0 becomes a curved patch (PN triangle) through its own corners,
// bent by the normals the disc gives for the reflection. Both sides of an edge use one shared curve, so no gaps open; an edge
// with one face, a flat panel's rim, stays straight.
namespace gt2::smooth {

struct Corner {
    std::array<float, 3> pos{}, normal{};  // metres; |normal| = 1, in the file's own axes
    std::array<float, 2> texel{};
    std::array<float, 3> weight{}; // of the triangle's own corners
};
using Surface = std::vector<std::vector<Corner>>; // per polygon of LOD 0: its triangles

constexpr int kSteps = 3; // each edge in three

// The console saved corners, so a roof line or a bumper is a few straight pieces. `full` (0..1) goes from the careful curve above to one that
// takes the bend from the panels themselves: faces that meet at less than kCrease are one curved sheet, sharper ones keep their edge, and
// the edge itself follows both sheets.
constexpr double kCreaseCos = .77; // 40 degrees

inline Surface Build(const CarLod& lod, bool full = false) {
    using V = std::array<double, 3>;
    const double s = CarBodyMetresPerUnit(lod);
    const auto add = [](V a, const V& b, double k = 1) { for (int i = 0; i < 3; i++) a[i] += b[i] * k; return a; };
    const auto dot = [](const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto unit = [&](V a) { const double l = std::sqrt(dot(a, a)); if (l > 1e-12) for (double& x : a) x /= l; return a; };
    const auto cross = [](const V& a, const V& b) { return V{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
    struct Tri { std::array<std::array<int, 3>, 3> at; std::array<V, 3> p, n, g; V face; std::array<std::array<double, 2>, 3> uv; bool flat; };
    std::vector<std::vector<Tri>> tris(lod.polygons.size());
    struct Curve { V sum{}; int n = 0; bool flat = false; std::vector<V> normals; };
    std::map<std::array<int, 3>, std::vector<std::pair<V, double>>> around; // the faces at a corner, by their angle there
    std::map<std::pair<std::array<int, 3>, std::array<int, 3>>, Curve> curves; // the control point near `first` of the edge first -> second
    std::map<std::pair<std::array<int, 3>, std::array<int, 3>>, int> faces;
    for (size_t i = 0; i < lod.polygons.size(); i++) {
        const CarPolygon& p = lod.polygons[i];
        static constexpr int kTri[3] = {0, 1, 2}, kQuad[6] = {0, 1, 3, 1, 2, 3}; // the PS1's split, as BuildCarMesh
        for (int t = 0; t < (p.IsQuad() ? 2 : 1); t++) {
            Tri tri{};
            for (int k = 0; k < 3; k++) {
                const size_t c = size_t((p.IsQuad() ? kQuad : kTri)[t * 3 + k]);
                const CarVertex& v = lod.vertices[p.vertex[c]];
                tri.at[size_t(k)] = {full && std::abs(v.x) < 4 ? 0 : v.x, v.y, v.z}; // the halves meet in the middle, a unit or two apart
                tri.p[size_t(k)] = {v.x * s, v.y * s, v.z * s};
                if (!lod.normals.empty()) {
                    const CarNormal& n = lod.normals[p.normal[c] % lod.normals.size()];
                    tri.n[size_t(k)] = unit({double(n.z), double(n.y), double(n.x)}); // the fields are stored back to front
                }
                tri.uv[size_t(k)] = {p.u[c] + .5, p.v[c] + .5};
            }
            // Normals that do not belong to this face (trim, lamps, the floor) do not bend it.
            const V face = unit(cross(add(tri.p[1], tri.p[0], -1), add(tri.p[2], tri.p[0], -1)));
            tri.face = face;
            if (full) {
                tri.flat = dot(face, face) < .5 || (p.primCode & CarPolygon::kCodeSemiTransparent);
                for (size_t k = 0; k < 3 && !tri.flat; k++) {
                    const V a = unit(add(tri.p[(k + 1) % 3], tri.p[k], -1)), b = unit(add(tri.p[(k + 2) % 3], tri.p[k], -1));
                    auto& f = around[tri.at[k]];
                    const double angle = std::acos(std::clamp(dot(a, b), -1., 1.));
                    bool known = false; // a lamp or a badge over its panel counts once
                    for (auto& [n, w] : f) if (dot(n, face) > .9998) known = true, w = std::max(w, angle);
                    if (!known) f.push_back({face, angle});
                }
            } else for (const V& n : tri.n) tri.flat = tri.flat || dot(n, n) < .5 || std::abs(dot(n, face)) < .6;
            for (size_t k = 0; !full && k < 3; k++)
                for (const size_t o : {(k + 1) % 3, (k + 2) % 3}) {
                    const V d = add(tri.p[o], tri.p[k], -1);
                    // The disc's normals are drawn for the shine and exaggerate the curve: a half of it, 2 cm at most.
                    double lift = tri.flat ? 0 : -dot(d, tri.n[k]) / 6;
                    const double most = std::min(std::sqrt(dot(d, d)) * .05, .02);
                    lift = std::clamp(lift, -most, most);
                    Curve& c = curves[{tri.at[k], tri.at[o]}];
                    c.sum = add(c.sum, tri.n[k], lift), c.n++;
                    c.flat = c.flat || tri.flat;
                }
            for (size_t k = 0; k < 3; k++) faces[std::minmax(tri.at[k], tri.at[(k + 1) % 3])]++;
            tris[i].push_back(tri);
        }
    }
    if (full)
        for (auto& list : tris)
            for (Tri& t : list)
                for (size_t k = 0; k < 3; k++) {
                    V n{};
                    for (const auto& [f, w] : around[t.at[k]]) if (dot(f, t.face) > kCreaseCos) n = add(n, f, w);
                    n = unit(n);
                    for (const size_t o : {(k + 1) % 3, (k + 2) % 3}) {
                        Curve& c = curves[{t.at[k], t.at[o]}];
                        c.flat = c.flat || t.flat;
                        bool known = false;
                        for (const V& m : c.normals) known = known || dot(m, n) > .995;
                        if (!known) c.normals.push_back(n);
                        if (c.n) continue;
                        c.n = 1, c.sum = add(t.p[o], t.p[k], -1); // the edge, bent below
                    }
                }
    if (full)
        for (auto& [ends, c] : curves) {
            const V d = c.sum;
            c.sum = {};
            if (c.normals.size() == 1) c.sum = add(c.sum, c.normals[0], -dot(d, c.normals[0]) / 3);
            else { // on two sheets at once: the shortest move that lies on both
                const V &a = c.normals[0], &b = c.normals[1];
                const double la = -dot(d, a) / 3, lb = -dot(d, b) / 3, ab = dot(a, b), det = std::max(.08, 1 - ab * ab);
                c.sum = add(add(c.sum, a, (la - ab * lb) / det), b, (lb - ab * la) / det);
            }
            const double l = std::sqrt(dot(c.sum, c.sum)), most = std::min(std::sqrt(dot(d, d)) * .09, .045);
            if (l > most) for (double& x : c.sum) x *= most / l;
        }
    if (full) // a corner that also belongs to a pillar would hump its end of a roof edge: both ends bend about alike
        for (auto& [ends, c] : curves) {
            const V& other = curves.at({ends.second, ends.first}).sum;
            const double l = std::sqrt(dot(c.sum, c.sum)), most = std::sqrt(dot(other, other)) * 1.5 + .002;
            if (l > most) for (double& x : c.sum) x *= most / l;
        }
    struct Laid { size_t polygon, first; std::array<V, 3> p; V face; double area; std::array<V, 7> c; };
    std::vector<Laid> laid;
    Surface out(lod.polygons.size());
    for (size_t i = 0; i < tris.size(); i++)
        for (const Tri& t : tris[i]) {
            const auto control = [&](size_t a, size_t b) {
                V p = add(t.p[a], add(t.p[b], t.p[a], -1), 1. / 3);
                const Curve& c = curves.at({t.at[a], t.at[b]});
                if (c.flat || faces.at(std::minmax(t.at[a], t.at[b])) < 2) return p;
                return add(p, c.sum, 1. / c.n);
            };
            const V b210 = control(0, 1), b120 = control(1, 0), b021 = control(1, 2), b012 = control(2, 1), b102 = control(2, 0), b201 = control(0, 2);
            V e{}, mean{};
            for (const V& c : {b210, b120, b021, b012, b102, b201}) e = add(e, c, 1. / 6);
            for (const V& c : t.p) mean = add(mean, c, 1. / 3);
            const V b111 = add(e, add(e, mean, -1), .5);
            const auto at = [&](int a, int b) {
                const double u = double(a) / kSteps, v = double(b) / kSteps, w = 1 - u - v; // corner 0, 1, 2
                Corner c;
                c.weight = {float(u), float(v), float(w)};
                V p{}, n{};
                p = add(p, t.p[0], u * u * u), p = add(p, t.p[1], v * v * v), p = add(p, t.p[2], w * w * w);
                p = add(p, b210, 3 * u * u * v), p = add(p, b120, 3 * u * v * v), p = add(p, b021, 3 * v * v * w);
                p = add(p, b012, 3 * v * w * w), p = add(p, b102, 3 * u * w * w), p = add(p, b201, 3 * u * u * w), p = add(p, b111, 6 * u * v * w);
                n = unit(add(add(add(n, t.n[0], u), t.n[1], v), t.n[2], w));
                for (size_t k = 0; k < 3; k++) c.pos[k] = float(p[k]), c.normal[k] = float(n[k]);
                for (size_t k = 0; k < 2; k++) c.texel[k] = float(t.uv[0][k] * u + t.uv[1][k] * v + t.uv[2][k] * w);
                return c;
            };
            if (full) laid.push_back({i, out[i].size(), t.p, t.face, {}, {b210, b120, b021, b012, b102, b201, b111}});
            for (int a = kSteps; a > 0; a--)
                for (int b = 0; a + b <= kSteps; b++) {
                    for (const Corner& c : {at(a, b), at(a - 1, b + 1), at(a - 1, b)}) out[i].push_back(c);
                    if (b > 0) for (const Corner& c : {at(a, b), at(a - 1, b), at(a, b - 1)}) out[i].push_back(c);
                }
        }
    // Lamps, badges and grilles that only lie on a panel take the panel's bend, or they would sink into it.
    const auto area = [&](const Laid& t) { const V n = cross(add(t.p[1], t.p[0], -1), add(t.p[2], t.p[0], -1)); return std::sqrt(dot(n, n)) / 2; };
    for (Laid& t : laid) t.area = area(t);
    constexpr size_t kEach = size_t(kSteps) * kSteps * 3;
    for (const Laid& t : laid) {
        std::array<V, kEach> moved;
        size_t found = 0;
        for (size_t k = 0; k < kEach; k++) {
            const Corner& c = out[t.polygon][t.first + k];
            V q{};
            for (size_t v = 0; v < 3; v++) q = add(q, t.p[v], c.weight[v]);
            moved[k] = {};
            double best = .015;
            for (const Laid& u : laid) {
                if (u.polygon == t.polygon || u.area < t.area * 1.2 || dot(u.face, t.face) < .97) continue;
                const double away = std::abs(dot(add(q, u.p[0], -1), u.face));
                if (away > best) continue;
                const V e = add(u.p[1], u.p[0], -1), f = add(u.p[2], u.p[0], -1), g = add(q, u.p[0], -1);
                const double ee = dot(e, e), ef = dot(e, f), ff = dot(f, f), ge = dot(g, e), gf = dot(g, f), det = ee * ff - ef * ef;
                if (det < 1e-12) continue;
                const double b = (ff * ge - ef * gf) / det, w = (ee * gf - ef * ge) / det, a = 1 - b - w;
                if (a < -.01 || b < -.01 || w < -.01) continue;
                best = away;
                V flat{}, bent{};
                flat = add(add(add(flat, u.p[0], a), u.p[1], b), u.p[2], w);
                bent = add(add(add(bent, u.p[0], a * a * a), u.p[1], b * b * b), u.p[2], w * w * w);
                const double k7[7] = {3 * a * a * b, 3 * a * b * b, 3 * b * b * w, 3 * b * w * w, 3 * a * w * w, 3 * a * a * w, 6 * a * b * w};
                for (size_t m = 0; m < 7; m++) bent = add(bent, u.c[m], k7[m]);
                moved[k] = add(add(add(q, bent), flat, -1), t.face, .001);
            }
            found += best < .015;
        }
        if (found != kEach) continue;
        for (size_t k = 0; k < kEach; k++) for (size_t x = 0; x < 3; x++) out[t.polygon][t.first + k].pos[x] = float(moved[k][x]);
    }
    // A panel that stayed flat, to less than a millimetre, needs no pieces: it is drawn as the disc has it.
    if (full)
        for (size_t i = 0; i < tris.size(); i++) {
            bool flat = true;
            for (size_t t = 0; t < tris[i].size() && flat; t++)
                for (size_t k = 0; k < kEach && flat; k++) {
                    const Corner& c = out[i][t * kEach + k];
                    V away{-double(c.pos[0]), -double(c.pos[1]), -double(c.pos[2])};
                    for (size_t v = 0; v < 3; v++) away = add(away, tris[i][t].p[v], c.weight[v]);
                    flat = dot(away, away) < .0008 * .0008;
                }
            if (!flat) continue;
            std::vector<Corner> whole;
            for (size_t t = 0; t < tris[i].size(); t++)
                for (size_t v = 0; v < 3; v++)
                    whole.push_back(*std::max_element(out[i].begin() + ptrdiff_t(t * kEach), out[i].begin() + ptrdiff_t((t + 1) * kEach), [&](const Corner& a, const Corner& b) { return a.weight[v] < b.weight[v]; }));
            out[i] = std::move(whole);
        }
    return out;
}

// Where a wheel's picture lies in the top left of the car's texture, in texels. The original stretches 0..47 over the rim's square,
// but nearly every picture is 47 texels wide: it sits half a texel off the axle, and the texture's edge cuts its circle flat on
// four sides. Neither shows until the wheel turns. `radius` stays inside the flat sides.
struct RimFace { float x = 23.5f, y = 23.5f, radius = 22.4f; };
template <class Opaque> // bool(int x, int y)
RimFace FindRimFace(const Opaque& opaque) {
    int low[2] = {48, 48}, high[2] = {-1, -1};
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 48; x++)
            if (opaque(x, y)) low[0] = std::min(low[0], x), high[0] = std::max(high[0], x), low[1] = std::min(low[1], y), high[1] = std::max(high[1], y);
    const int width = high[0] - low[0] + 1, height = high[1] - low[1] + 1;
    if (width < 40 || std::abs(width - height) > 1) return {};
    return {float(low[0]) + float(width) * .5f, float(low[1]) + float(height) * .5f, float(std::min(width, height)) * .5f - 1.1f};
}

constexpr int kRimSides = 32;
constexpr size_t kRimVertices = size_t(kRimSides) * 3; // of RoundWheel's rim

// A wheel built at the origin with its 16-sided strips rounded: `vertices` = the strips' triangle pairs, the rim's 12 vertices last.
// The rim becomes a disc of kRimVertices with the picture's middle on the axle.
template <class Vertex>
std::vector<Vertex> RoundWheel(const std::vector<Vertex>& in, const RimFace& face = {}) {
    std::vector<Vertex> out;
    const size_t strips = in.size() - 12;
    for (size_t i = 0; i + 5 < strips; i += 6) {
        // the ring of the quad: triangles (a b c)(a c d)
        const Vertex ring[4] = {in[i], in[i + 1], in[i + 2], in[i + 5]};
        const auto angle = [](const Vertex& v) { return std::atan2(v.pos[1], v.pos[2]); };
        const auto radius = [](const Vertex& v) { return std::hypot(v.pos[1], v.pos[2]); };
        // which side runs along the circle: a-b or a-d
        const auto apart = [&](const Vertex& p, const Vertex& q) { const float d = std::abs(angle(p) - angle(q)); return std::min(d, 6.2831853f - d); };
        const bool ab = apart(ring[0], ring[1]) > apart(ring[0], ring[3]);
        const Vertex from[2] = {ring[0], ab ? ring[3] : ring[1]}, to[2] = {ab ? ring[1] : ring[3], ring[2]};
        const auto step = [&](int side) { return std::abs(apart(from[side], to[side]) - .3927f) < .03f; };
        const auto hub = [&](int side) { return radius(from[side]) < 1e-3f && radius(to[side]) < 1e-3f; }; // a disc's middle
        const bool arc = (step(0) || hub(0)) && (step(1) || hub(1)) && (hub(0) || hub(1) || apart(from[0], from[1]) < .05f);
        const int steps = arc ? 3 : 1;
        const auto point = [&](int side, int k) {
            const Vertex &p = from[side], &q = to[side];
            Vertex v = p;
            const float t = float(k) / float(steps), r = (radius(p) + (radius(q) - radius(p)) * t);
            float y = p.pos[1] + (q.pos[1] - p.pos[1]) * t, z = p.pos[2] + (q.pos[2] - p.pos[2]) * t;
            const float l = std::max(std::hypot(y, z), 1e-6f);
            v.pos[0] = p.pos[0] + (q.pos[0] - p.pos[0]) * t, v.pos[1] = y / l * r, v.pos[2] = z / l * r;
            return v;
        };
        for (int k = 0; k < steps; k++) {
            const Vertex a = point(0, k), b = point(0, k + 1), c = point(1, k + 1), d = point(1, k);
            if (ab) out.insert(out.end(), {a, b, c, a, c, d});
            else out.insert(out.end(), {a, d, c, a, c, b});
        }
    }
    const Vertex *rim = &in[strips], &right = rim[0], &corner = rim[1], &below = rim[5]; // BuildWheelMesh's c1, c0 and c3
    const auto place = [&](float s, float t) { // -1..1 across the picture
        Vertex v = corner;
        for (int k = 0; k < 3; k++) v.pos[k] = (right.pos[k] + below.pos[k]) * .5f + s * (right.pos[k] - corner.pos[k]) * .5f + t * (below.pos[k] - corner.pos[k]) * .5f;
        v.texel[0] = face.x + s * face.radius, v.texel[1] = face.y + t * face.radius;
        return v;
    };
    for (int k = 0; k < kRimSides; k++) {
        const float a = float(k) * 6.2831853f / float(kRimSides), b = float(k + 1) * 6.2831853f / float(kRimSides);
        out.insert(out.end(), {place(0, 0), place(std::cos(a), std::sin(a)), place(std::cos(b), std::sin(b))});
    }
    return out;
}

} // namespace gt2::smooth
