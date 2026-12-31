#pragma once
// Where a car's tailpipe is, for the fire and the smoke of any car. The bodies have no such point: their pipes are
// painted on the bumper. So the lower rear is drawn flat, 1 cm a pixel, and searched for a dark mouth in a brighter ring that the
// other side of the bumper does not have. Cars without one get a pipe at the usual place on the left.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "gt2formats/car_model.h"
#include "gt2formats/car_texture.h"

namespace gt2view {

struct Tailpipe {
    float x = -.45f, y = .10f, z = 2.f; // metres in the car's space: x right, y up, z back
    bool twin = false, found = false;   // twin: one more at -x
};

inline Tailpipe FindTailpipe(const gt2::CarModel& model, const gt2::CarTexture& texture, size_t paint = 0) {
    constexpr int kW = 200, kH = 64, kLow = 14; // x -1..1 m, y -0.14..0.5 m
    Tailpipe out;
    if (model.lods.empty()) return out;
    const gt2::CarLod& lod = model.lods[0];
    const double unit = std::pow(2.0, lod.scale - 16) / 4096;
    std::vector<float> shade(size_t(kW) * kH, -1.f), depth(size_t(kW) * kH, -1e9f);
    std::array<std::vector<uint8_t>, gt2::CarTexture::kClutCount> tiles;
    struct Corner { double x, y, z, u, v; };
    const auto triangle = [&](const Corner& a, const Corner& b, const Corner& c, const gt2::CarPolygon& p) {
        const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-9) return;
        const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x})))), x1 = std::min(kW - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y})))), y1 = std::min(kH - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                const double px = x + .5, py = y + .5;
                const double w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area, w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area, w2 = 1 - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                const size_t at = size_t(y) * kW + size_t(x);
                const float z = float(w0 * a.z + w1 * b.z + w2 * c.z);
                if (z <= depth[at]) continue;
                float light = (p.r * .3f + p.g * .59f + p.b * .11f);
                if (p.IsTextured()) {
                    auto& tile = tiles[p.palette % tiles.size()];
                    if (tile.empty()) tile = texture.DecodeRgba(paint, p.palette);
                    const int u = std::clamp(int(w0 * a.u + w1 * b.u + w2 * c.u), 0, gt2::CarTexture::kWidth - 1), v = std::clamp(int(w0 * a.v + w1 * b.v + w2 * c.v), 0, gt2::CarTexture::kHeight - 1);
                    const uint8_t* t = &tile[(size_t(v) * gt2::CarTexture::kWidth + size_t(u)) * 4];
                    if (t[3] == 0) continue;
                    light = t[0] * .3f + t[1] * .59f + t[2] * .11f;
                }
                depth[at] = z, shade[at] = light;
            }
    };
    for (const gt2::CarPolygon& p : lod.polygons) {
        std::array<Corner, 4> c{};
        for (size_t i = 0; i < (p.IsQuad() ? 4u : 3u); i++) {
            const gt2::CarVertex& v = lod.vertices.at(p.vertex[i]);
            c[i] = {v.x * unit * 100 + kW / 2, v.y * unit * 100 + kLow, v.z * unit, p.u[i] + .5, p.v[i] + .5};
        }
        triangle(c[0], c[1], c[2], p);
        if (p.IsQuad()) triangle(c[0], c[2], c[3], p);
    }
    const auto at = [&](int x, int y) { return shade[size_t(y) * kW + size_t(x)]; };
    // A window's ring against its middle, and against the same window of the other side.
    float best = 0;
    int bestX = 0, bestY = 0, floor = kH;
    for (int x = 40; x < kW - 40; x++) for (int y = 0; y < kH; y++) if (at(x, y) >= 0) { floor = std::min(floor, y); break; }
    const auto mouth = [&](int cx, int cy, int half, int high, float& unlike) {
        float inside = 0, differs = 0;
        int in = 0, all = 0;
        std::array<std::array<float, 256>, 2> ring; // the lower and the upper half
        std::array<size_t, 2> n{};
        for (int y = cy - high - 2; y <= cy + high + 2; y++)
            for (int x = cx - half - 2; x <= cx + half + 2; x++) {
                const float v = at(x, y), other = at(kW - 1 - x, y);
                if (v < 0 || other < 0) return 0.f;
                differs += std::abs(v - other), all++;
                const float dx = float(x - cx) / float(half), dy = float(y - cy) / float(high), r = dx * dx + dy * dy;
                const size_t upper = y > cy;
                if (r < .36f) inside += v, in++;
                else if (r > .6f && r < 1.7f && n[upper] < ring[0].size()) ring[upper][n[upper]++] = v;
            }
        unlike = differs / float(all);
        float least = 1e9f;
        for (size_t h = 0; h < 2; h++) { // both halves are brighter than the mouth, but a third of each may be in the dark
            std::sort(ring[h].begin(), ring[h].begin() + ptrdiff_t(n[h]));
            float bright = 0;
            for (size_t i = n[h] / 3; i < n[h]; i++) bright += ring[h][i];
            least = std::min(least, bright / float(std::max<size_t>(1, n[h] - n[h] / 3)));
        }
        return least - inside / float(std::max(1, in));
    };
    for (const bool pair : {false, true}) { // first a pipe on one side only, then one like it on both
        for (int cy = floor + 4; cy <= std::min(kH - 8, floor + 28); cy++)
            for (int cx = 22; cx < (pair ? kW / 2 : kW - 22); cx++)
                for (const auto& [half, high] : {std::pair{4, 3}, std::pair{5, 4}, std::pair{6, 3}}) {
                    if (std::abs(cx - kW / 2) < (pair ? 14 : 18)) continue;
                    float unlike = 0;
                    const float ring = mouth(cx, cy, half, high, unlike);
                    const float score = std::min(ring, 60.f) + (pair ? 0.f : std::min(unlike, 40.f)) - 1.2f * float(std::max(0, cy - floor - 14));
                    if (ring > (pair ? 12 : 6) && (pair || unlike > 6) && score > best) best = score, bestX = cx, bestY = cy, out.twin = pair;
                }
        if (best > 0) break;
    }
    out.found = best > 0;
    if (out.found) out.x = (float(bestX) + .5f - kW / 2) / 100, out.y = (float(bestY) + .5f - kLow) / 100;
    else out.y = float(std::min(floor, 30) + 12 - kLow) / 100;
    // The rearmost of the body around it: the flame comes out of the bumper, not from inside.
    float back = -1e9f;
    const int px = std::clamp(int(out.x * 100) + kW / 2, 8, kW - 9), py = std::clamp(int(out.y * 100) + kLow, 4, kH - 5);
    for (int y = py - 4; y <= py + 4; y++) for (int x = px - 6; x <= px + 6; x++) back = std::max(back, depth[size_t(y) * kW + size_t(x)]);
    if (back < .5f) for (const gt2::CarVertex& v : lod.vertices) back = std::max(back, float(v.z * unit) - .1f);
    out.z = back + .01f;
    return out;
}

} // namespace gt2view
