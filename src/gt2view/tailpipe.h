#pragma once
// Where a car's tailpipe is, for the fire and the smoke of any car. The bodies have no such point: their pipes are
// painted on the bumper. So the lower rear is drawn flat, 1 cm a pixel, and searched for a dark mouth in a brighter ring, and for
// fine drawing that the other side of the bumper has not (one pipe) or has as well (one on each side). Cars without any get a pipe
// at the usual place on the left. An imported GT4 body has its pipes as small cards or tubes of their own: FindPipeCards.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

#include "gt2formats/car_model.h"
#include "gt2formats/car_texture.h"

namespace gt2view {

struct Tailpipe {
    float x = -.45f, y = .10f, z = 2.f; // metres in the car's space: x right, y up, z back
    bool twin = false, found = false;   // twin: one more at -x
};

struct RearView { // the lower rear drawn flat, 1 cm a pixel
    static constexpr int kW = 200, kH = 64, kLow = 14; // x -1..1 m, y -0.14..0.5 m
    std::vector<float> shade = std::vector<float>(size_t(kW) * kH, -1.f), depth = std::vector<float>(size_t(kW) * kH, -1e9f);
};

inline void DrawRear(RearView& view, const gt2::CarModel& model, const gt2::CarTexture& texture, size_t paint = 0) {
    constexpr int kW = RearView::kW, kH = RearView::kH, kLow = RearView::kLow;
    auto& [shade, depth] = view;
    if (model.lods.empty()) return;
    const gt2::CarLod& lod = model.lods[0];
    const double unit = std::pow(2.0, lod.scale - 16) / 4096;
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
}

inline Tailpipe FindTailpipe(const gt2::CarModel& model, const gt2::CarTexture& texture, size_t paint = 0) {
    constexpr int kW = RearView::kW, kH = RearView::kH, kLow = RearView::kLow;
    Tailpipe out;
    if (model.lods.empty()) return out;
    const gt2::CarLod& lod = model.lods[0];
    const double unit = std::pow(2.0, lod.scale - 16) / 4096;
    RearView view;
    DrawRear(view, model, texture, paint);
    const auto& [shade, depth] = view;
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
    { // One pipe or two: the sides are never drawn quite alike, so their fine drawing is compared, wherever it is within a few centimetres.
        std::vector<float> fine(shade.size(), 0.f), sum(shade.size(), 0.f);
        const auto lit = [&](int x, int y) { return 16 * std::sqrt(std::max(0.f, at(x, y))); }; // dark on dark counts too
        for (int y = 1; y < kH - 1; y++)
            for (int x = 1; x < kW - 1; x++) {
                float mean = 0;
                bool whole = true;
                for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) whole &= at(x + i, y + j) >= 0, mean += lit(x + i, y + j) / 9;
                if (whole) fine[size_t(y) * kW + size_t(x)] = std::abs(lit(x, y) - mean);
            }
        for (int y = 4; y < kH - 4; y++)
            for (int x = 6; x < kW - 6; x++)
                for (int j = -4; j <= 4; j++) for (int i = -6; i <= 6; i++) sum[size_t(y) * kW + size_t(x)] += fine[size_t(y + j) * kW + size_t(x + i)] / 117;
        const auto drawn = [&](int x, int y) { return sum[size_t(std::clamp(y, 0, kH - 1)) * kW + size_t(std::clamp(x, 0, kW - 1))]; };
        float most = 0, both = 0;
        int mostX = 0, mostY = 0, bothX = 0, bothY = 0;
        for (int cy = floor + 4; cy <= std::min(kH - 8, floor + 24); cy++)
            for (int cx = 22; cx < kW - 22; cx++) {
                const int aside = std::abs(cx - kW / 2);
                if (aside < 16) continue;
                float mirror = 0;
                for (int j = -2; j <= 2; j++) for (int i = -7; i <= 7; i++) mirror = std::max(mirror, drawn(kW - 1 - cx + i, cy + j));
                if (const float only = drawn(cx, cy) - mirror; only > most) most = only, mostX = cx, mostY = cy;
                if (const float pair = std::min(drawn(cx, cy), mirror); aside >= 24 && aside < 70 && cx < kW / 2 && pair > both) both = pair, bothX = cx, bothY = cy;
            }
        const bool single = best > 0 && !out.twin;
        if (most > 2.8f && most > .142f * both) {
            if (!single || most > 6) bestX = mostX, bestY = mostY;
            best = 1, out.twin = false;
        } else if (best > 0 || both > 20) {
            if (both > 4) bestX = bothX, bestY = bothY;
            best = 1, out.twin = true;
        }
        out.found = best > 0;
    }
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

// The pipes of a body with real geometry, `triangles` three corners each in metres of the car's space with their texture coordinates:
// textured cards of 5 to 22 cm that face back, or short round tubes, low at the rear. At most two a side, {x, y, z} of their mouths.
struct PipeCorner { float x, y, z, u, v; };
inline std::vector<std::array<float, 3>> FindPipeCards(const std::vector<std::vector<PipeCorner>>& primitives) {
    struct Card { float x, y, z, w; bool tube; };
    std::vector<Card> cards;
    float rear = -1e9f, ground = 1e9f;
    for (const auto& p : primitives) for (const PipeCorner& c : p) rear = std::max(rear, c.z), ground = std::min(ground, c.y);
    for (const auto& p : primitives) {
        // The pieces that hang together by their corners. Only the rear's: the rest of the car has no pipes to look for.
        std::vector<size_t> near;
        for (size_t t = 0; t + 2 < p.size(); t += 3)
            if (std::max({p[t].z, p[t + 1].z, p[t + 2].z}) > rear - .65f && std::min({p[t].y, p[t + 1].y, p[t + 2].y}) < ground + .55f) near.push_back(t);
        std::vector<size_t> parent(near.size());
        for (size_t i = 0; i < parent.size(); i++) parent[i] = i;
        const auto root = [&](size_t i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
        std::map<std::array<int, 3>, size_t> corners;
        const auto key = [](const PipeCorner& c) { return std::array<int, 3>{int(std::lround(c.x * 5000)), int(std::lround(c.y * 5000)), int(std::lround(c.z * 5000))}; };
        for (size_t i = 0; i < near.size(); i++)
            for (size_t k = 0; k < 3; k++)
                if (const auto [it, fresh] = corners.try_emplace(key(p[near[i] + k]), i); !fresh) parent[root(i)] = root(it->second);
        std::map<size_t, std::vector<size_t>> pieces;
        for (size_t i = 0; i < near.size(); i++) pieces[root(i)].push_back(near[i]);
        for (const auto& [at, piece] : pieces) {
            if (piece.size() < 2 || piece.size() > 60) continue;
            std::array<float, 5> lo, hi;
            lo.fill(1e9f), hi.fill(-1e9f);
            for (const size_t t : piece) for (size_t k = 0; k < 3; k++) {
                const PipeCorner& c = p[t + k];
                const float v[5] = {c.x, c.y, c.z, c.u, c.v};
                for (size_t a = 0; a < 5; a++) lo[a] = std::min(lo[a], v[a]), hi[a] = std::max(hi[a], v[a]);
            }
            const float w = hi[0] - lo[0], h = hi[1] - lo[1], deep = hi[2] - lo[2], x = (lo[0] + hi[0]) / 2, y = (lo[1] + hi[1]) / 2;
            if (std::abs(x) < .12f || std::abs(x) > .8f || w < .05f || h < .045f || h > .15f || y > .31f || hi[2] < rear - .3f) continue;
            if (hi[3] - lo[3] < .01f && hi[4] - lo[4] < .01f) continue; // its second layer, the shine
            // A card's corners are its box's, a tube's keep off them.
            bool round = true, card = piece.size() <= 4 && w < .23f && deep < .07f, tube = piece.size() >= 8 && w < .14f && w / h > .7f && w / h < 1.5f && deep < .4f;
            for (const size_t t : piece) for (size_t k = 0; k < 3; k++) {
                const float dx = std::abs(p[t + k].x - x) / (w / 2), dy = std::abs(p[t + k].y - y) / (h / 2);
                card = card && dy > .85f && (dx > .85f || piece.size() > 2);
                round = round && dx * dx + dy * dy < 1.25f;
            }
            float mouth = 0; // a flat square that closes a pipe of any shape
            for (const size_t t : piece)
                if (std::min({p[t].z, p[t + 1].z, p[t + 2].z}) > hi[2] - .005f)
                    mouth += std::abs((p[t + 1].x - p[t].x) * (p[t + 2].y - p[t].y) - (p[t + 1].y - p[t].y) * (p[t + 2].x - p[t].x)) / 2;
            tube = tube && (round || mouth > .7f * w * h);
            if (card || tube) cards.push_back({x, y, hi[2], w, tube});
        }
    }
    if (cards.empty()) return {};
    // Silencers hang as cards in front of their pipes, lamps and reflectors sit higher: the pipes are the rearmost of the low ones.
    float low = 1e9f, back = -1e9f;
    for (const Card& c : cards) low = std::min(low, c.y);
    for (const Card& c : cards) if (c.y < low + .09f) back = std::max(back, c.z);
    std::erase_if(cards, [&](const Card& c) { return c.y > low + .09f || c.z < back - .1f; });
    std::array<std::vector<std::array<float, 3>>, 2> sides;
    for (const Card& c : cards) {
        auto& side = sides[c.x > 0];
        const auto add = [&](float x) {
            for (const auto& tip : side) if (std::abs(tip[0] - x) < .05f) return;
            if (side.size() < 2) side.push_back({x, c.y, c.z + .01f});
        };
        if (c.w > .158f && c.z < back - .03f) continue; // the silencer behind them
        if (c.w > .158f) add(c.x - c.w / 4), add(c.x + c.w / 4); // both pipes on one card, a single oval is narrower
        else add(c.x);
    }
    auto out = sides[0];
    out.insert(out.end(), sides[1].begin(), sides[1].end());
    return out;
}

} // namespace gt2view
