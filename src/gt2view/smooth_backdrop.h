#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace gt2 {

// The sky of a course is a dome of some hundred large flat panels, each with a straight colour ramp, so every edge
// shows as a crease. The panels are cut finer here and each point takes the mean colour of the sky around it.
// Positions stay on the panels, and next to a textured panel (a hole in this mesh) the colours stay the disc's.
struct SkyCorner { std::array<float, 3> pos, color; };
using SkyTriangle = std::array<SkyCorner, 3>;

inline std::vector<SkyTriangle> SmoothSky(const std::vector<SkyTriangle>& in, size_t maxTriangles) {
    using V = std::array<double, 3>;
    const auto cross = [](const V& a, const V& b) { return V{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
    const auto dot = [](const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto unit = [&](V a) { const double l = std::sqrt(std::max(dot(a, a), 1e-12)); return V{a[0] / l, a[1] / l, a[2] / l}; };
    int cut = 8;
    while (cut > 1 && in.size() * size_t(cut * cut) > maxTriangles) --cut;
    if (cut < 2) return in;
    struct Panel { std::array<V, 3> row; const SkyTriangle* t; };
    std::vector<Panel> panels;
    for (const SkyTriangle& t : in) {
        std::array<V, 3> p;
        for (size_t i = 0; i < 3; ++i) p[i] = {t[i].pos[0], t[i].pos[1], t[i].pos[2]};
        std::array<V, 3> row{cross(p[1], p[2]), cross(p[2], p[0]), cross(p[0], p[1])};
        const double det = dot(p[0], row[0]);
        if (std::abs(det) < 1) continue; // seen edge-on
        for (V& r : row) for (double& x : r) x /= det;
        panels.push_back({row, &t});
    }
    // The colour of the disc's sky in one direction: the nearest panel there. False: no panel.
    const auto look = [&](const V& d, V& color) {
        double nearest = 0;
        for (const Panel& p : panels) {
            const double a = dot(p.row[0], d), b = dot(p.row[1], d), c = dot(p.row[2], d), s = a + b + c;
            if (s <= nearest || std::min({a, b, c}) < -1e-6 * s) continue;
            nearest = s;
            for (size_t k = 0; k < 3; ++k) color[k] = (a * (*p.t)[0].color[k] + b * (*p.t)[1].color[k] + c * (*p.t)[2].color[k]) / s;
        }
        return nearest > 0;
    };
    // How far around a corner to look, in radians: half the panels that meet there, so a sun of small panels stays small.
    const auto keyOf = [](const std::array<float, 3>& p) { return std::array<int, 3>{int(std::lround(p[0])), int(std::lround(p[1])), int(std::lround(p[2]))}; };
    std::map<std::array<int, 3>, std::array<double, 2>> edges;
    for (const SkyTriangle& t : in)
        for (size_t i = 0; i < 3; ++i)
            for (size_t j = 0; j < 3; ++j) if (i != j) {
                const V a = unit({t[i].pos[0], t[i].pos[1], t[i].pos[2]}), b = unit({t[j].pos[0], t[j].pos[1], t[j].pos[2]});
                auto& e = edges[keyOf(t[i].pos)];
                e[0] += std::sqrt(std::max(0., 2 - 2 * dot(a, b))), e[1] += 1;
            }
    const auto reachAt = [&](const SkyCorner& c) { const auto& e = edges[keyOf(c.pos)]; return std::min(.2, .55 * e[0] / e[1]); };
    const auto smooth = [&](const SkyCorner& at, double widest) {
        const V d = unit({at.pos[0], at.pos[1], at.pos[2]});
        const V side = unit(cross(d, std::abs(d[1]) < .9 ? V{0, 1, 0} : V{1, 0, 0})), up = cross(side, d);
        for (double reach = widest; reach > .01; reach *= .7) {
            V sum{}, c{};
            double weight = 0;
            bool whole = look(d, c);
            const auto add = [&](double w) { for (size_t k = 0; k < 3; ++k) sum[k] += w * c[k]; weight += w; };
            if (whole) add(1);
            for (int ring = 1; ring <= 3 && whole; ++ring) {
                const double r = reach * ring / 3, w = 1 - .28 * ring;
                for (int i = 0; i < 6 * ring && whole; ++i) {
                    const double a = 6.283185307 * i / (6 * ring), x = r * std::cos(a), y = r * std::sin(a);
                    whole = look({d[0] + side[0] * x + up[0] * y, d[1] + side[1] * x + up[1] * y, d[2] + side[2] * x + up[2] * y}, c);
                    if (whole) add(w);
                }
            }
            if (whole) return std::array<float, 3>{float(sum[0] / weight), float(sum[1] / weight), float(sum[2] / weight)};
        }
        return at.color;
    };
    std::map<std::array<int, 3>, std::array<float, 3>> done;
    std::vector<SkyTriangle> out;
    out.reserve(in.size() * size_t(cut * cut));
    for (const SkyTriangle& t : in) {
        const std::array<double, 3> wide{reachAt(t[0]), reachAt(t[1]), reachAt(t[2])};
        const auto point = [&](int i, int j) {
            const float b = float(i) / float(cut), c = float(j) / float(cut), a = float(cut - i - j) / float(cut);
            SkyCorner o{};
            for (size_t k = 0; k < 3; ++k) {
                o.pos[k] = a * t[0].pos[k] + b * t[1].pos[k] + c * t[2].pos[k];
                o.color[k] = a * t[0].color[k] + b * t[1].color[k] + c * t[2].color[k];
            }
            const auto key = keyOf(o.pos);
            const auto known = done.find(key);
            o.color = known != done.end() ? known->second : (done[key] = smooth(o, a * wide[0] + b * wide[1] + c * wide[2]));
            return o;
        };
        for (int i = 0; i < cut; ++i)
            for (int j = 0; i + j < cut; ++j) {
                out.push_back({point(i, j), point(i + 1, j), point(i, j + 1)});
                if (i + j + 1 < cut) out.push_back({point(i + 1, j), point(i + 1, j + 1), point(i, j + 1)});
            }
    }
    return out;
}

} // namespace gt2
