#pragma once
#include "gt2formats/track.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <span>
#include <tuple>
#include <vector>

namespace gt2view {
// The red and white of a disc course's kerbs (ground.cpp surface 1) as even stripes, which shaders/asphalt.glsl paints with
// a clean edge instead of the disc's small, blurred picture. A face keeps the stripes its own picture has; concrete and
// yellow kerbs are left as they are.
struct KerbStripes {
    int axis = -1;              // the texel axis the stripes follow one another on, -1 = not painted
    float scale = 0, start = 0; // stripe number at a texel: even = red, odd = white
    float level = 1;            // 0-1, how light the picture is
    // For SceneVertex::coverage: kKerbMark + this.
    float At(float u, float v) const { return std::round(level * 7) * 64 + start + scale * (axis == 1 ? v : u); }
};

class KerbPaint {
public:
    KerbPaint(const gt2::Track& track, std::span<const uint16_t> words) : track_(track), words_(words) {}

    KerbStripes Of(const gt2::TrackPolygon& p) {
        if (((p.flags >> 9) & 15) != 1 || !p.IsTextured() || (p.primCode & 2) || words_.size() < 1024 * 512) return {};
        const auto& uv = track_.uvTable[p.uvIndex].nearSet;
        const size_t n = p.IsQuad() ? 4 : 3;
        const auto [ul, uh] = std::minmax_element(uv.u.begin(), uv.u.begin() + n);
        const auto [vl, vh] = std::minmax_element(uv.v.begin(), uv.v.begin() + n);
        const auto [at, fresh] = made_.try_emplace({uv.tpage, uv.clut, *ul, *uh, *vl, *vh});
        if (fresh) at->second = Fit(uv, {*ul, *vl}, {*uh, *vh});
        return at->second;
    }

    // The chunk's road faces in order.
    std::vector<KerbStripes> Of(const gt2::TrackChunk& chunk) {
        std::vector<KerbStripes> out;
        std::set<uint16_t> painted;
        auto corners = [](const gt2::TrackPolygon& p) { return std::span(p.vertex.data(), p.IsQuad() ? 4 : 3); };
        for (const auto& p : chunk.road.polygons) {
            out.push_back(Of(p));
            if (out.back().axis >= 0) for (const uint16_t v : corners(p)) painted.insert(v);
        }
        for (size_t i = 0; i < out.size(); ++i) if (out[i].axis == -2) {
            int shared = 0;
            for (const uint16_t v : corners(chunk.road.polygons[i])) shared += int(painted.count(v));
            out[i].axis = shared >= 2 ? 0 : -1;
        }
        return out;
    }

private:
    uint16_t Texel(const gt2::TrackUvSet& uv, int u, int v) const {
        auto word = [&](size_t x, size_t y) { return words_[(y & 511) * 1024 + (x & 1023)]; };
        const unsigned depth = std::min((uv.tpage >> 7) & 3, 2), x = (uv.tpage & 15) * 64, y = ((uv.tpage >> 4) & 1) * 256;
        const uint16_t packed = word(x + (unsigned(u) >> (2 - depth)), y + size_t(v));
        if (depth == 2) return packed;
        const unsigned bits = depth == 0 ? 4 : 8, index = (packed >> ((unsigned(u) & ((1u << (2 - depth)) - 1)) * bits)) & ((1u << bits) - 1);
        return word((uv.clut & 63) * 16 + index, uv.clut >> 6);
    }

    KerbStripes Fit(const gt2::TrackUvSet& uv, std::array<int, 2> lo, std::array<int, 2> hi) const {
        std::array<std::vector<float>, 2> row{std::vector<float>(size_t(hi[0] - lo[0] + 1)), std::vector<float>(size_t(hi[1] - lo[1] + 1))};
        float reds = 0, tinted = 0, light = 0;
        const float all = float(row[0].size() * row[1].size());
        for (int v = lo[1]; v <= hi[1]; ++v) for (int u = lo[0]; u <= hi[0]; ++u) {
            const uint16_t c = Texel(uv, u, v);
            const float r = float(c & 31), g = float((c >> 5) & 31), b = float((c >> 10) & 31), top = std::max({r, g, b, 1.f});
            const float red = std::clamp((r - std::max(g, b)) / top / .36f, 0.f, 1.f);
            reds += red; tinted += red < .5f && top - std::min({r, g, b}) > .45f * top ? 1.f : 0.f;
            light += top / (red > .5f ? 17.5f : 29.f);
            row[0][size_t(u - lo[0])] += red / float(row[1].size());
            row[1][size_t(v - lo[1])] += red / float(row[0].size());
        }
        if (tinted > .15f * all) return {};
        KerbStripes out;
        light = std::min(light / all, 1.f);
        if (reds < .06f * all) { // grey: a white stripe where it joins a painted face, else concrete
            if (light > .4f) out.axis = -2, out.start = 1.5f, out.level = std::sqrt(light);
            return out;
        }
        out.level = light > .3f ? std::sqrt(light) : light; // old dirt goes, night stays
        auto spread = [](const std::vector<float>& q) { float m = 0, s = 0; for (float x : q) m += x / float(q.size()); for (float x : q) s += (x - m) * (x - m) / float(q.size()); return s; };
        out.axis = spread(row[1]) >= spread(row[0]) ? 1 : 0;
        const auto& q = row[size_t(out.axis)];
        const float size = float(q.size());
        if (spread(q) < .012f) { // one colour
            out.start = reds > .5f * all ? .5f : 1.5f;
            return out;
        }
        float mid = (*std::min_element(q.begin(), q.end()) + *std::max_element(q.begin(), q.end())) / 2, best = -1;
        for (float count = 1; count <= std::min(16.f, size / 2); count += .25f) for (float start = 0; start < 2; start += .125f) {
            float fit = 0, sum = 0;
            for (size_t i = 0; i < q.size(); ++i) {
                const float phase = std::fmod(start + count * (float(i) + .5f) / size, 2.f);
                fit += (phase < 1 ? 1.f : -1.f) * (q[i] - mid); sum += std::abs(q[i] - mid);
            }
            fit = fit / std::max(sum, 1e-3f) - .004f * count;
            if (fit > best) best = fit, out.scale = count / size, out.start = start - count / size * float(lo[size_t(out.axis)]);
        }
        if (best < .62f) return {};
        return out;
    }

    const gt2::Track& track_;
    std::span<const uint16_t> words_;
    std::map<std::tuple<uint16_t, uint16_t, int, int, int, int>, KerbStripes> made_;
};
} // namespace gt2view
