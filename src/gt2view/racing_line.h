#pragma once
// Ours: the racing line painted on the road ahead of the player: arrows that say what to do there at the speed the car has
// now. Green: keep your foot in. Yellow: as fast as it goes, ease off. Red: too fast, brake.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "gt2view/scene_types.h"

namespace gt2view {

class RacingLine {
public:
    using Vec = std::array<float, 3>;
    struct Point { // one every kStep metres of the course
        Vec left{}, right{};  // the road half an arrow beside the line, metres
        bool road = false;    // false: no road found here, nothing is drawn
        float length = 0;     // metres to the next point
        float limit = 999;    // what the car can carry here, m/s
        float braking = .05f; // metres of road a car needs for each (m/s)^2 it loses
    };
    enum Show : int { kOff = 0, kBraking = 1, kFull = 2 };
    static constexpr float kStep = 3, kHalfWidth = .55f;
    static constexpr float kReserve = 1.12f; // nobody brakes like the computer: this much more road
    static constexpr float kReaction = .2f;  // seconds between seeing a colour and doing something
    static constexpr int kArrow = 36, kRibbon = 18;
    static constexpr uint32_t kVertices = SceneRendererState::kRacingLineVertices;

    // A new race, or new limits (the tyres wore down): from the end of the road backwards, how fast the car may be at every point.
    void Set(std::vector<Point> points, bool open) { points_ = std::move(points), open_ = open; Solve(); }
    std::vector<Point>& Points() { return points_; }
    void Solve() {
        const size_t n = points_.size();
        allowed_.assign(n, 999);
        if (n < 2) return;
        float v = 999;
        for (size_t k = open_ ? n : n * 2; k-- > 0;) { // a circuit twice: its first corner is ahead of its last straight; where a road has ended the list may still bend
            const Point& p = points_[k % n];
            v = std::min(open_ && !p.road ? 999.f : p.limit, std::sqrt(v * v + p.length / std::max(p.braking * kReserve, 1e-4f)));
            allowed_[k % n] = v;
        }
    }
    bool Empty() const { return points_.size() < 2; }
    float Allowed(size_t i) const { return allowed_[i % allowed_.size()]; }

    // 0 green, 1 yellow, 2 red, and everything between.
    static float Heat(float speed, float allowed) {
        const float r = speed / std::max(allowed, 1.f);
        return std::clamp((r - .9f) / .09f, 0.f, 1.f) + std::clamp((r - 1.01f) / .06f, 0.f, 1.f);
    }
    static std::array<float, 3> Colour(float heat) {
        constexpr float c[3][3] = {{.05f, .85f, .22f}, {1.f, .80f, .02f}, {1.f, .07f, .03f}};
        const int i = heat < 1 ? 0 : 1;
        const float t = std::clamp(heat - float(i), 0.f, 1.f);
        return {c[i][0] + (c[i + 1][0] - c[i][0]) * t, c[i][1] + (c[i + 1][1] - c[i][1]) * t, c[i][2] + (c[i + 1][2] - c[i][2]) * t};
    }
    // The start: the line comes from under the car, wherever it stands on the grid, and joins the best way round further on.
    static float StartLength(float aside) { return std::clamp(std::abs(aside) * 18, 30.f, 120.f); } // metres, `aside` = from the line to the car
    static float StartShare(float metres, float aside) { return 1 - Smooth(metres / StartLength(aside)); } // of `aside`, so far along
    static float Reach(float speed) { return std::clamp(70 + speed * 3.2f, 90.f, 240.f); } // metres

    // The vertices of this moment: the first half takes the road's own light away, the second half adds the colour.
    std::vector<SceneVertex> Build(float along, float speed, int show) const {
        std::vector<SceneVertex> out;
        if (Empty() || show == kOff) return out;
        const size_t n = points_.size();
        const float reach = Reach(speed), first = along / kStep;
        for (size_t i = size_t(std::max(0.f, std::ceil(first))); ; i++) {
            const float ahead = (float(i) - first) * kStep;
            if (ahead > reach || (open_ && i + 1 >= n)) break;
            const Point &p = points_[i % n], &q = points_[(i + 1) % n];
            if (!p.road || !q.road) continue;
            const size_t soon = i + size_t(speed * kReaction / kStep + .5f);
            const float heat = Heat(speed, Allowed(open_ ? std::min(soon, n - 1) : soon));
            float alpha = Smooth((ahead - 1) / 6) * Smooth((reach - ahead) / 45) * .92f;
            if (show == kBraking) alpha *= Smooth((heat - .25f) / .6f);
            if (alpha < .02f) continue;
            const float far = Smooth((ahead - 70) / 25); // far away the arrows are thinner than a pixel: one band instead
            const auto colour = Colour(heat);
            if (far < .98f) Arrow(p, q, colour, alpha * (1 - far), out);
            if (far > .02f) Ribbon(p, q, colour, alpha * far * .75f, out);
            if (out.size() + kArrow + kRibbon > kVertices / 2) break;
        }
        const size_t half = out.size();
        out.resize(half * 2);
        for (size_t i = 0; i < half; i++) {
            SceneVertex& light = out[half + i] = out[i];
            const float a = out[i].color[0]; // Corner() leaves the cover here
            const auto& c = colours_[i];
            for (size_t k = 0; k < 3; k++) light.color[k] = a * c[k] * .9f, out[i].color[k] = a * kRoad;
        }
        colours_.clear();
        return out;
    }

private:
    static constexpr float kRoad = .34f, kLift = .025f;
    static float Smooth(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
    void Corner(const Point& p, const Point& q, float side, float t, const std::array<float, 3>& colour, float alpha, std::vector<SceneVertex>& out) const {
        SceneVertex v{};
        const float s = side * .5f + .5f;
        for (size_t k = 0; k < 3; k++) {
            const float a = p.left[k] + (p.right[k] - p.left[k]) * s, b = q.left[k] + (q.right[k] - q.left[k]) * s;
            v.pos[k] = a + (b - a) * t;
        }
        v.pos[1] += kLift;
        v.color[0] = v.color[1] = v.color[2] = alpha;
        v.flags = kCourseDecal;
        out.push_back(v), colours_.push_back(colour);
    }
    void Arrow(const Point& p, const Point& q, const std::array<float, 3>& c, float alpha, std::vector<SceneVertex>& out) const {
        constexpr float at[4] = {0, .04f, .34f, .38f}, cover[4] = {0, 1, 1, 0}, kBack = .28f; // shares of the way to the next point
        for (const float side : {-1.f, 1.f})
            for (int s = 0; s < 3; s++) {
                const auto corner = [&](int edge, bool tip) { Corner(p, q, tip ? 0 : side, at[edge] + (tip ? kBack : 0), c, alpha * cover[edge], out); };
                corner(s, false), corner(s + 1, false), corner(s + 1, true), corner(s, false), corner(s + 1, true), corner(s, true);
            }
    }
    void Ribbon(const Point& p, const Point& q, const std::array<float, 3>& c, float alpha, std::vector<SceneVertex>& out) const {
        constexpr float at[4] = {-1, -.6f, .6f, 1}, cover[4] = {0, 1, 1, 0};
        for (int s = 0; s < 3; s++) {
            const auto corner = [&](int edge, float t) { Corner(p, q, at[edge], t, c, alpha * cover[edge], out); };
            corner(s, 0), corner(s + 1, 0), corner(s + 1, 1), corner(s, 0), corner(s + 1, 1), corner(s, 1);
        }
    }

    std::vector<Point> points_;
    std::vector<float> allowed_;
    mutable std::vector<std::array<float, 3>> colours_;
    bool open_ = false;
};

} // namespace gt2view
