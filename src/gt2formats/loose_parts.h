#pragma once
// Ours: which pieces of a car's body can come off without leaving a hole (Body Shop > Styling). The models do not name their
// parts, so a piece is found by its shape: something that hangs together, does not hang together with the body, stands where such
// a part stands, and has the body closed underneath. Metres, +y up, -z the nose; the same rule for GT2, GT4 and our own bodies.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace gt2::loose {
using Vec3 = std::array<float, 3>;
struct Triangle {
    std::array<Vec3, 3> at;
    std::array<uint32_t, 3> vertex{}; // the file's own vertices, where they tell pieces apart (`own` below)
    bool glass = false; // closes the body, but never comes off
};
struct Part { std::vector<uint32_t> triangles; Vec3 lo{}, hi{}; float covered = 0, gap = 0, hole = 0, foot = 0; };

struct Body {
    std::span<const Triangle> t;
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    std::vector<std::array<uint32_t, 3>> weld; // corners that meet within 4 mm are one
    std::vector<Vec3> points;

    explicit Body(std::span<const Triangle> triangles) : t(triangles), weld(triangles.size()) {
        std::map<std::array<int, 3>, uint32_t> seen;
        for (size_t i = 0; i < t.size(); i++) for (size_t v = 0; v < 3; v++) {
            const Vec3& p = t[i].at[v];
            std::array<int, 3> key;
            for (size_t k = 0; k < 3; k++) key[k] = int(std::lround(p[k] / .004f)), lo[k] = std::min(lo[k], p[k]), hi[k] = std::max(hi[k], p[k]);
            const auto [it, added] = seen.emplace(key, uint32_t(points.size()));
            if (added) points.push_back(p);
            weld[i][v] = it->second;
        }
    }
    float Length() const { return hi[2] - lo[2]; }
    float Width() const { return hi[0] - lo[0]; }
    float Height() const { return hi[1] - lo[1]; }

    // The pieces that hang together, by meeting corners or (`own`) by the vertices they share in the file.
    std::vector<Part> Pieces(bool own) const {
        uint32_t n = 0;
        const auto id = [&](size_t i, size_t v) { return own ? t[i].vertex[v] : weld[i][v]; };
        for (size_t i = 0; i < t.size(); i++) for (size_t v = 0; v < 3; v++) n = std::max(n, id(i, v) + 1);
        std::vector<uint32_t> up(n);
        for (uint32_t i = 0; i < n; i++) up[i] = i;
        const auto root = [&](uint32_t a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
        for (size_t i = 0; i < t.size(); i++) up[root(id(i, 1))] = root(id(i, 0)), up[root(id(i, 2))] = root(id(i, 0));
        std::map<uint32_t, size_t> where;
        std::vector<Part> out;
        for (size_t i = 0; i < t.size(); i++) {
            const auto [it, added] = where.emplace(root(id(i, 0)), out.size());
            if (added) out.push_back({{}, {1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}});
            Part& p = out[it->second];
            p.triangles.push_back(uint32_t(i));
            for (const Vec3& c : t[i].at) for (size_t k = 0; k < 3; k++) p.lo[k] = std::min(p.lo[k], c[k]), p.hi[k] = std::max(p.hi[k], c[k]);
        }
        return out;
    }
    // The highest surface at (x, z) among the triangles whose mark is `mark`; -1 = none.
    float Top(const std::vector<uint8_t>& marks, uint8_t mark, float x, float z) const {
        float best = -1;
        for (size_t i = 0; i < t.size(); i++) {
            if (marks[i] != mark) continue;
            const auto& [a, b, c] = t[i].at;
            const float d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
            if (std::abs(d) < 1e-9f) continue;
            const float u = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d, v = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d;
            if (u < -1e-3f || v < -1e-3f || u + v > 1.001f) continue;
            best = std::max(best, u * a[1] + v * b[1] + (1 - u - v) * c[1]);
        }
        return best;
    }
    // How long the edges are that would be open without the part and were not before.
    float Hole(const std::vector<uint8_t>& marks) const {
        std::map<std::pair<uint32_t, uint32_t>, std::array<int, 2>> edges; // all, without the part
        for (size_t i = 0; i < t.size(); i++) for (size_t v = 0; v < 3; v++) {
            const uint32_t a = weld[i][v], b = weld[i][(v + 1) % 3];
            if (a == b) continue;
            auto& e = edges[std::minmax(a, b)];
            e[0]++, e[1] += !marks[i];
        }
        float sum = 0;
        for (const auto& [e, n] : edges)
            if (n[1] == 1 && n[0] > 1) sum += std::hypot(points[e.first][0] - points[e.second][0], points[e.first][1] - points[e.second][1], points[e.first][2] - points[e.second][2]);
        return sum;
    }
};

// A piece in the open: it lies over the body with air or a joint between, and nothing lies over it. `marks`: pieces already taken.
inline bool Stands(const Body& body, const Part& p, std::vector<uint8_t> marks, bool upright = false) {
    for (const uint32_t i : p.triangles) marks[i] = 1;
    int over = 0, under = 0;
    for (int i = 0; i < 9; i++) for (int j = 0; j < 5; j++) {
        const float x = p.lo[0] + (p.hi[0] - p.lo[0]) * (.06f + .88f * float(i) / 8), z = p.lo[2] + (p.hi[2] - p.lo[2]) * (.1f + .8f * float(j) / 4);
        const float top = body.Top(marks, 1, x, z), rest = body.Top(marks, 0, x, z);
        if (top > 0) (rest < 0 || (top > rest + .005f && top < rest + .45f) ? over : under)++;
    }
    return over + under ? over > 4 * under : upright;
}

// The rear spoiler: a blade across the tail with its legs and end plates. Empty: none, or it would leave a hole.
inline Part FindSpoiler(const Body& body, bool own) {
    const float L = body.Length(), W = body.Width(), H = body.Height(), high = body.lo[1] + .42f * H;
    std::vector<Part> tail;
    std::vector<uint8_t> marks(body.t.size());
    Part part{{}, {1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    const auto take = [&](const Part& p) {
        for (const uint32_t i : p.triangles) part.triangles.push_back(i), marks[i] = 1;
        for (size_t k = 0; k < 3; k++) part.lo[k] = std::min(part.lo[k], p.lo[k]), part.hi[k] = std::max(part.hi[k], p.hi[k]);
    };
    for (Part& p : body.Pieces(own)) {
        if (p.lo[2] < body.hi[2] - .32f * L || p.lo[1] < high || p.triangles.size() * 4 > body.t.size() || body.t[p.triangles[0]].glass) continue;
        if (p.hi[0] - p.lo[0] > .55f * W && Stands(body, p, std::vector<uint8_t>(body.t.size()))) take(p);
        else tail.push_back(std::move(p));
    }
    if (part.triangles.empty()) return {};
    const Vec3 blade = part.lo;
    for (bool more = true; more;) { // what touches the blade and stands up with it
        more = false;
        for (Part& p : tail) {
            bool near = !p.triangles.empty();
            for (size_t k = 0; k < 3; k++) near &= p.hi[k] > part.lo[k] - .012f && p.lo[k] < part.hi[k] + .012f;
            if (!near || p.hi[1] > part.hi[1] + .06f || p.lo[2] < blade[2] - .28f || p.lo[1] < blade[1] - .32f || !Stands(body, p, marks, true)) continue;
            take(p), p.triangles.clear(), more = true;
        }
    }
    std::vector<float> gaps;
    int seen = 0, covered = 0;
    for (int i = 0; i < 15; i++) for (int j = 0; j < 5; j++) {
        const float x = (part.lo[0] + (part.hi[0] - part.lo[0]) * float(i) / 14) * .9f, z = part.lo[2] + (part.hi[2] - part.lo[2]) * (.07f + .6f * float(j) / 4);
        const float deck = body.Top(marks, 0, x, z), top = body.Top(marks, 1, x, z);
        if (top < 0) continue;
        seen++, covered += deck > high;
        if (deck > 0) gaps.push_back(top - deck);
    }
    float foot = 1e9f; // how far above the body its lowest place is: a blade whose stands stay behind hangs high
    for (const uint32_t i : part.triangles) for (const Vec3& v : body.t[i].at)
        if (const float deck = body.Top(marks, 0, v[0] * .97f, std::min(v[2], body.hi[2] - .03f * L)); deck > 0) foot = std::min(foot, v[1] - deck);
    part.foot = foot > 1e8f ? 0 : foot;
    part.covered = seen ? float(covered) / float(seen) : 0, part.hole = body.Hole(marks);
    if (!gaps.empty()) std::nth_element(gaps.begin(), gaps.begin() + ptrdiff_t(gaps.size() / 2), gaps.end()), part.gap = gaps[gaps.size() / 2];
    return part;
}
constexpr bool ComesOff(const Part& p) { return !p.triangles.empty() && p.covered > .9f && p.hole < .05f && p.gap > .02f && p.foot < .06f; }

// Pieces on both sides of the car whose place `fits` knows, off without a hole; else none.
template <class Fits>
std::vector<uint32_t> Pair(const Body& body, bool own, Fits fits) {
    std::vector<uint32_t> out;
    std::vector<uint8_t> marks(body.t.size());
    std::array<bool, 2> sides{};
    for (const Part& p : body.Pieces(own)) {
        if (p.triangles.size() * 4 > body.t.size() || body.t[p.triangles[0]].glass || !fits(p)) continue;
        sides[p.lo[0] + p.hi[0] > 0] = true;
        for (const uint32_t i : p.triangles) out.push_back(i), marks[i] = 1;
    }
    if (!sides[0] || !sides[1] || body.Hole(marks) > .05f) return {};
    return out;
}

enum class Kind { kSpoiler, kRails };
// The triangles of that part, empty where the model has none that comes off. `ownVertices`: Triangle::vertex is filled in.
inline std::vector<uint32_t> Find(const Body& body, Kind kind, bool ownVertices) {
    const float H = body.Height(), half = body.Width() / 2;
    std::vector<uint32_t> best;
    for (const bool own : {false, true}) {
        if (own && !ownVertices) break;
        std::vector<uint32_t> found;
        if (kind == Kind::kSpoiler) { // the way that finds more of it
            Part p = FindSpoiler(body, own);
            if (ComesOff(p) && p.triangles.size() > best.size()) best = std::move(p.triangles);
        } else found = Pair(body, own, [&](const Part& p) {
            const float x = std::abs(p.lo[0] + p.hi[0]) / 2, wide = p.hi[0] - p.lo[0], length = p.hi[2] - p.lo[2];
            const float low = (p.lo[1] - body.lo[1]) / H;
            return low > .8f && x > .4f * half && length > .7f && wide < .2f;
        });
        if (!found.empty()) return found;
    }
    return best;
}
} // namespace gt2::loose
