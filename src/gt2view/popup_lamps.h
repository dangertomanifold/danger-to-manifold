#pragma once
// Ours: pop-up headlamps that move. The cars come with two finished shapes of their lamps, stowed and raised, one for each
// position of the light switch. Fit() finds the raised housing among the triangles that belong to the lights being on,
// and the hinge that carries its lid down onto the stowed one. Drawing the housing with Pose() shows every position between the two;
// nothing is uploaded again while it moves.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <set>
#include <span>
#include <vector>

namespace gt2view::popup {
inline constexpr float kTravelSeconds = .75f; // stowed to raised, as the electric motors of the period needed
inline constexpr float kLift = .045f;         // metres a housing must rise above its lid; lit lenses alone do not

struct Triangle {
    std::array<std::array<float, 3>, 3> p{};
    bool raised = false; // belongs to the lights being on; otherwise to the lights being off
    bool moves = false;  // the answer: part of the housing
};

// The housing's way down in the car's side view (z, y): a turn about a hinge, or a straight drop.
struct Motion {
    bool valid = false, turns = false;
    float angle = 0;            // radians from raised to stowed
    float z = 0, y = 0;         // the hinge when it turns, the whole drop when it does not
    std::array<float, 3> lens{}; // the middle of the raised housing's face
    // Column-major matrix in the car's space. `raise`: 0 stowed, 1 raised.
    std::array<float, 16> Pose(float raise) const {
        std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const float down = 1 - std::clamp(raise, 0.f, 1.f);
        if (!turns) { m[13] = y * down, m[14] = z * down; return m; }
        const float c = std::cos(angle * down), s = std::sin(angle * down);
        m[5] = c, m[6] = s, m[9] = -s, m[10] = c; // y' = c y - s z, z' = s y + c z
        m[13] = y - c * y + s * z, m[14] = z - s * y - c * z;
        return m;
    }
    std::array<float, 3> At(std::array<float, 3> p, float raise) const {
        const auto m = Pose(raise);
        return {p[0], m[5] * p[1] + m[9] * p[2] + m[13], m[6] * p[1] + m[10] * p[2] + m[14]};
    }
};

// How far along its way the housing is for a motor that starts and stops softly.
inline float Ease(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
inline float Step(float t, bool up, float seconds) { return std::clamp(t + (up ? seconds : -seconds) / kTravelSeconds, 0.f, 1.f); }

// The part of a surface that faces the sky, whichever way its triangles are wound.
struct Lid {
    double area = 0, y = 0, z = 0, ny = 0, nz = 0;
    bool Add(const Triangle& t) {
        double e[2][3], n[3];
        for (size_t k = 0; k < 3; k++) e[0][k] = t.p[1][k] - t.p[0][k], e[1][k] = t.p[2][k] - t.p[0][k];
        for (size_t k = 0; k < 3; k++) n[k] = e[0][(k + 1) % 3] * e[1][(k + 2) % 3] - e[0][(k + 2) % 3] * e[1][(k + 1) % 3];
        const double size = std::hypot(n[0], n[1], n[2]), up = n[1] < 0 ? -1 : 1;
        if (size < 1e-9 || n[1] * up < .72 * size) return false;
        area += size, ny += n[1] * up, nz += n[2] * up;
        for (const auto& p : t.p) y += p[1] * size / 3, z += p[2] * size / 3;
        return true;
    }
};

// The height of the topmost surface over a point of the ground; below any car where there is none.
inline float SurfaceAt(std::span<const Triangle> triangles, float x, float z) {
    float top = -1;
    for (const Triangle& t : triangles) {
        const auto &a = t.p[0], &b = t.p[1], &c = t.p[2];
        if (std::min({a[2], b[2], c[2]}) > z || std::max({a[2], b[2], c[2]}) < z || std::min({a[0], b[0], c[0]}) > x || std::max({a[0], b[0], c[0]}) < x) continue;
        const float area = (b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]);
        if (std::abs(area) < 1e-7f) continue; // on edge: it has no top
        const float u = ((x - a[0]) * (c[2] - a[2]) - (z - a[2]) * (c[0] - a[0])) / area;
        const float v = ((b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0])) / area;
        if (u < -1e-3f || v < -1e-3f || u + v > 1.001f) continue;
        top = std::max(top, a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1]));
    }
    return top;
}

// `triangles`: the light switch's branches on one side of the nose. `body`: what never changes around them. Many cars keep the
// stowed lid in the body itself; their housing then sinks through it.
inline Motion Fit(std::span<Triangle> triangles, std::span<const Triangle> body = {}) {
    using Corner = std::array<int, 3>;
    const auto corner = [](const std::array<float, 3>& p, float grid) { return Corner{int(std::lround(p[0] * grid)), int(std::lround(p[1] * grid)), int(std::lround(p[2] * grid))}; };
    Motion motion;
    // Whatever both branches repeat in the same place stands still.
    const auto key = [&](const Triangle& t) { std::array<Corner, 3> k{corner(t.p[0], 250), corner(t.p[1], 250), corner(t.p[2], 250)}; std::sort(k.begin(), k.end()); return k; };
    std::set<std::array<Corner, 3>> seen[2];
    for (const Triangle& t : triangles) seen[t.raised].insert(key(t));
    std::vector<Triangle> under(body.begin(), body.end()); // the closed nose
    std::vector<size_t> own;
    Lid stowed;
    for (size_t i = 0; i < triangles.size(); i++) {
        const Triangle& t = triangles[i];
        const bool shared = seen[!t.raised].contains(key(t));
        if (!t.raised) under.push_back(t);
        if (!t.raised && !shared) stowed.Add(t);
        if (t.raised && !shared) own.push_back(i);
    }

    // The housing: what hangs together with anything that stands well above the closed nose.
    std::vector<size_t> parent(own.size());
    std::iota(parent.begin(), parent.end(), size_t(0));
    const auto root = [&](size_t i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
    std::map<Corner, size_t> corners;
    for (size_t i = 0; i < own.size(); i++) for (const auto& p : triangles[own[i]].p) {
        const auto [it, fresh] = corners.emplace(corner(p, 500), i);
        if (!fresh) parent[root(i)] = root(it->second);
    }
    struct Box { float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; float lift = 0; };
    const auto above = [&](const std::array<float, 3>& p) { const float floor = SurfaceAt(under, p[0], p[2]); return floor < 0 ? 0 : p[1] - floor; };
    std::map<size_t, Box> parts;
    for (size_t i = 0; i < own.size(); i++) for (const auto& p : triangles[own[i]].p) {
        Box& box = parts[root(i)];
        for (int k = 0; k < 3; k++) box.lo[k] = std::min(box.lo[k], p[size_t(k)]), box.hi[k] = std::max(box.hi[k], p[size_t(k)]);
        box.lift = std::max(box.lift, above(p));
    }
    Box housing;
    for (const auto& [id, box] : parts) if (box.lift > kLift) {
        for (int k = 0; k < 3; k++) housing.lo[k] = std::min(housing.lo[k], box.lo[k]), housing.hi[k] = std::max(housing.hi[k], box.hi[k]);
        housing.lift = std::max(housing.lift, box.lift);
    }
    if (housing.lift <= 0) return motion;
    Lid raised;
    std::vector<std::array<float, 3>> points;
    std::array<float, 3> hinge{0, 0, -1e9f};
    std::array<double, 2> lens{};
    double face = 0;
    for (size_t i = 0; i < own.size(); i++) {
        const Box& box = parts[root(i)];
        bool inside = true; // the glass and the bulb sit in the housing without touching it
        for (int k = 0; k < 3; k++) inside &= box.lo[k] > housing.lo[k] - .02f && box.hi[k] < housing.hi[k] + .02f;
        if (!inside) continue;
        Triangle& t = triangles[own[i]];
        t.moves = true;
        points.insert(points.end(), t.p.begin(), t.p.end());
        if (above({(t.p[0][0] + t.p[1][0] + t.p[2][0]) / 3, (t.p[0][1] + t.p[1][1] + t.p[2][1]) / 3, (t.p[0][2] + t.p[1][2] + t.p[2][2]) / 3}) > 0 && raised.Add(t))
            for (const auto& p : t.p) if (p[2] > hinge[2]) hinge = p;
        const double front = std::abs((t.p[1][0] - t.p[0][0]) * (t.p[2][1] - t.p[0][1]) - (t.p[1][1] - t.p[0][1]) * (t.p[2][0] - t.p[0][0]));
        face += front;
        for (int k = 0; k < 2; k++) lens[size_t(k)] += front * (t.p[0][size_t(k)] + t.p[1][size_t(k)] + t.p[2][size_t(k)]) / 3;
    }
    motion.lens = {float(lens[0] / std::max(face, 1e-9)), std::max(float(lens[1] / std::max(face, 1e-9)), housing.hi[1] - housing.lift * .5f), housing.lo[2]};
    motion.valid = true;
    // How far the housing still looks out of the closed nose at the end of a motion.
    const auto left = [&](const Motion& m) { float most = 0; for (const auto& p : points) most = std::max(most, above(m.At(p, 0))); return most; };
    if (stowed.area > raised.area * .3 && raised.area > 0) {
        for (Lid* lid : {&stowed, &raised}) lid->y /= lid->area, lid->z /= lid->area;
        // Lay the raised lid on the stowed one: the turn between their slopes, then the point that the whole move leaves in place.
        const double a = std::atan2(stowed.nz, stowed.ny) - std::atan2(raised.nz, raised.ny);
        const double c = std::cos(a), s = std::sin(a);
        const double ty = stowed.y - (c * raised.y - s * raised.z), tz = stowed.z - (s * raised.y + c * raised.z);
        Motion laid = motion;
        if (std::abs(a) > .06 && std::abs(a) < 1.6) {
            const double half = 2 * (1 - c); // |I - R|^2
            laid.turns = true, laid.angle = float(a);
            laid.y = float(((1 - c) * ty - s * tz) / half), laid.z = float((s * ty + (1 - c) * tz) / half);
        } else laid.y = float(stowed.y - raised.y), laid.z = float(stowed.z - raised.z);
        if (left(laid) < .035f) return laid;
    }
    if (hinge[2] > -1e8f) { // a lid hinged at its back edge, turned until it is under the closed nose
        Motion turn = motion;
        turn.turns = true, turn.y = hinge[1] - .01f, turn.z = hinge[2];
        for (turn.angle = -.1f; turn.angle > -1.3f; turn.angle -= .02f) if (left(turn) < .008f) return turn;
    }
    motion.y = -housing.lift;
    return motion;
}
} // namespace gt2view::popup
