#pragma once
#include "gt2formats/units.h"
// The four tyres of the race HUD, one picture for both things a driver asks of them: how high a tyre is filled is the tread
// it has left, its colour is its temperature. Painted once into a small atlas; a frame places tinted quads (race_gauges.h).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gt2view/race_gauge_font.h"
#include "gt2view/race_gauges.h"

namespace gt2view {

constexpr int kTyreAtlasW = 512, kTyreAtlasH = 128;
struct TyreState {
    double heat = 0; // -1 stone cold .. 0 the rubber's best .. 1 overheated
    int degrees = 0; // C
    double tread = 1; // 1 = new, 0 = worn out
    double damage = 0; // 0 .. 1, a red rim
    std::optional<std::array<uint8_t, 3>> colour; // in place of the one of `heat`
};

// Blue, green, yellow, orange, red.
inline std::array<uint8_t, 3> TyreHeatColour(double heat) {
    struct Stop { double at; double c[3]; };
    static constexpr Stop kStops[] = {{-1, {70, 140, 255}}, {-.45, {60, 200, 235}}, {-.1, {70, 215, 95}}, {.12, {70, 215, 95}}, {.4, {250, 215, 50}}, {.7, {255, 135, 25}}, {1, {240, 40, 35}}};
    heat = std::clamp(heat, -1.0, 1.0);
    size_t i = 1;
    while (i + 1 < std::size(kStops) && kStops[i].at < heat) i++;
    const Stop &a = kStops[i - 1], &b = kStops[i];
    const double t = std::clamp((heat - a.at) / (b.at - a.at), 0.0, 1.0);
    std::array<uint8_t, 3> out{};
    for (size_t k = 0; k < 3; k++) out[k] = uint8_t(std::lround(a.c[k] + (b.c[k] - a.c[k]) * t));
    return out;
}

namespace tyre_gauge {
constexpr double kW = 8, kH = 14, kEdge = 1.25; // HUD pixels: one tyre and the dark rim around it
constexpr double kFigure = 5.6;                  // the height of the degrees
constexpr int kFigureCell = 32, kFigureH = 52, kFigureTop = 6; // texels; a digit is 40 high

inline double Box(double x, double y, double w, double h, double r) { // the distance to a rounded box around 0, 0
    const double dx = std::abs(x) - w / 2 + r, dy = std::abs(y) - h / 2 + r;
    return std::hypot(std::max(dx, 0.0), std::max(dy, 0.0)) + std::min(std::max(dx, dy), 0.0) - r;
}
} // namespace tyre_gauge

// Cells: the dark tyre with its rim, the white tread with its grooves, then the figures 0..9 in one row.
inline std::vector<uint32_t> PaintTyreAtlas() {
    using namespace tyre_gauge;
    std::vector<uint32_t> px(size_t(kTyreAtlasW) * kTyreAtlasH);
    const auto put = [&](int x, int y, double alpha, int c) {
        if (x < 0 || y < 0 || x >= kTyreAtlasW || y >= kTyreAtlasH) return;
        px[size_t(y) * kTyreAtlasW + size_t(x)] = uint32_t(std::lround(std::clamp(alpha, 0.0, 1.0) * 255)) << 24 | uint32_t(c) * 0x10101u;
    };
    const double s = kTyreAtlasH / (kH + 2 * kEdge);
    const int w = int((kW + 2 * kEdge) * s);
    for (int y = 0; y < kTyreAtlasH; y++)
        for (int x = 0; x < w; x++) {
            const double u = (x + .5) / s - kW / 2 - kEdge, v = (y + .5) / s - kH / 2 - kEdge;
            put(x, y, .82 * std::clamp(-Box(u, v, kW + 2 * kEdge - .3, kH + 2 * kEdge - .3, 3.2) * s * .6, 0.0, 1.0), 14);
            const double tyre = std::clamp(-Box(u, v, kW, kH, 2.1) * s + .5, 0.0, 1.0);
            const double groove = std::min(std::abs(std::abs(u) - 1.45), 9.0), sipe = std::abs(std::remainder(v + std::abs(u) * .55, 2.8));
            const double cut = std::max(std::clamp((.36 - groove) * s + .5, 0.0, 1.0), std::abs(u) > 1.45 ? std::clamp((.26 - sipe) * s + .5, 0.0, 1.0) : 0.0);
            put(w + x, y, tyre, int(std::lround(255 - 120 * cut)));
        }
    const gauge_font::Font& font = gauge_font::kNumber;
    const auto hex = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
    for (int i = 0; i < font.count; i++) { // white on a soft dark rim, readable over any scenery
        const gauge_font::Glyph& g = font.glyphs[i];
        if (g.code < '0' || g.code > '9') continue;
        const int x0 = 2 * w + (g.code - '0') * kFigureCell, ox = (kFigureCell - g.width) / 2;
        const auto ink = [&](int x, int y) {
            x -= ox, y -= kFigureTop;
            if (x < 0 || y < 0 || x >= g.width || y >= g.height) return 0.0;
            const char* at = font.coverage + 2 * (g.offset + uint32_t(y * g.width + x));
            return (hex(at[0]) * 16 + hex(at[1])) / 255.0;
        };
        for (int y = 0; y < kFigureH; y++)
            for (int x = 0; x < kFigureCell; x++) {
                double rim = 0;
                for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) if (dx * dx + dy * dy <= 18) rim = std::max(rim, ink(x + dx, y + dy));
                const double in = ink(x, y), a = std::max(in, rim * .8);
                if (a > 0) put(x0 + x, y, a, int(std::lround(255 * in / a)));
            }
    }
    return px;
}

// One place for all four: the middle of the panel in the HUD's 320 x 240 layout. FL, FR, RL, RR.
inline std::vector<GaugeQuad> BuildTyres(const std::array<TyreState, 4>& tyres, double x, double y, bool figures) {
    using namespace tyre_gauge;
    std::vector<GaugeQuad> out;
    const double s = kTyreAtlasH / (kH + 2 * kEdge), cell = int((kW + 2 * kEdge) * s);
    const auto quad = [&](double x0, double y0, double x1, double y1, double u0, double v0, double u1, double v1, std::array<uint8_t, 3> colour) {
        GaugeQuad q;
        q.x = {float(x0), float(x1), float(x1), float(x0)}, q.y = {float(y0), float(y0), float(y1), float(y1)};
        q.u = {float(u0), float(u1), float(u1), float(u0)}, q.v = {float(v0), float(v0), float(v1), float(v1)}, q.color = colour;
        out.push_back(q);
    };
    for (size_t i = 0; i < 4; i++) {
        const TyreState& t = tyres[i];
        const double w = kW + 2 * kEdge, h = kH + 2 * kEdge, left = x + (i & 1 ? 1.2 : -1.2 - w), top = y + (i & 2 ? 1 : -1 - h);
        if (t.damage > 0) quad(left - 1, top - 1, left + w + 1, top + h + 1, cell, 0, 2 * cell, kTyreAtlasH, {uint8_t(90 + 165 * std::min(t.damage, 1.0)), 25, 25});
        quad(left, top, left + w, top + h, 0, 0, cell, kTyreAtlasH, {255, 255, 255});
        const auto colour = t.colour ? *t.colour : TyreHeatColour(t.heat);
        std::array<uint8_t, 3> gone = colour; // the tread that is gone, a ghost of the colour
        for (auto& c : gone) c = uint8_t(c * 30 / 100);
        quad(left, top, left + w, top + h, cell, 0, 2 * cell, kTyreAtlasH, gone);
        const double level = (kEdge + kH * (1 - std::clamp(t.tread, 0.06, 1.0))) / h;
        quad(left, top + h * level, left + w, top + h, cell, kTyreAtlasH * level, 2 * cell, kTyreAtlasH, colour);
        if (!figures) continue;
        const std::string text = std::to_string(std::clamp(gt2::DisplayHeat(t.degrees), 0, 999)); // outside, beside its tyre
        const double k = kFigure / 40, wide = 23 * k, y0 = top + h / 2 - kFigure / 2 - kFigureTop * k;
        double at = i & 1 ? left + w + .8 : left - .8 - wide * double(text.size());
        for (char c : text) {
            const double u = 2 * cell + (c - '0') * kFigureCell;
            quad(at + (wide - kFigureCell * k) / 2, y0, at + (wide + kFigureCell * k) / 2, y0 + kFigureH * k, u, 0, u + kFigureCell, kFigureH, {255, 255, 255});
            at += wide;
        }
    }
    return out;
}

} // namespace gt2view
