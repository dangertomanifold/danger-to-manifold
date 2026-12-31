#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numeric>
#include <optional>
#include <vector>

// Ours: the carbon bonnet of weight reduction stage 3, for any body. No list of cars: the bonnet is found by looking at the
// body from above. It ends at the windscreen (where the surface starts to climb to the roof) and at the panel gaps drawn in
// the car's own texture; where no gap is drawn, at the edge of the flat part. The carbon is a second copy of the triangles
// there with a texture of its own, laid out from above, so gaps, vents and shading of the original stay visible.
namespace gt2::carbon {

// Car axes: +Y up, -Z front, metres. `colour` = the texel at a corner weight, alpha 0 = a hole.
struct Triangle { std::array<std::array<float, 3>, 3> pos{}; uint32_t surface = 0; };
struct Sample { std::array<uint8_t, 4> rgba{}; bool fixed = false, glass = false; }; // fixed: the same in every paint (glass, lamps, badges)
using Sampler = std::function<Sample(size_t triangle, float b, float c)>; // the weights of corners 1 and 2

constexpr int kGrid = 320, kSide = 640; // the search grid and the texture, both over kSpan x kSpan metres from the nose
constexpr float kSpan = 2.5f;

struct Hood {
    float nose = 0;
    int left = 0, front = 0, width = 0, depth = 0; // the part of a kSide x kSide picture that `texels` holds
    std::vector<uint32_t> texels;    // width x depth RGBA8, alpha 0 outside the bonnet
    std::vector<float> height;       // kGrid x kGrid, the highest surface; -1e9 = none
    std::vector<uint8_t> covered;    // kGrid x kGrid
    float area = 0, gap = 0;         // square metres; how clearly the side gaps show
    std::array<float, 2> Texel(const float* p) const { return {(p[0] + kSpan / 2) * (kSide / kSpan) - float(left), (p[2] - nose) * (kSide / kSpan) - float(front)}; }
    // The triangle belongs to the bonnet's upper skin.
    bool Takes(const std::array<std::array<float, 3>, 3>& t) const {
        const float g = kGrid / kSpan;
        // A lamp or a grille right under the front edge stands upright: from above it is a sliver, and the weave would run down it.
        const auto edge = [&](int k, size_t axis) { return t[size_t(k)][axis] - t[0][axis]; };
        const float nx = edge(1, 1) * edge(2, 2) - edge(1, 2) * edge(2, 1), ny = edge(1, 2) * edge(2, 0) - edge(1, 0) * edge(2, 2),
                    nz = edge(1, 0) * edge(2, 1) - edge(1, 1) * edge(2, 0);
        const float up = std::abs(ny) / std::max(1e-9f, std::sqrt(nx * nx + ny * ny + nz * nz));
        if (up < .3f) return false;
        int inside = 0, looked = 0;
        for (int a = 0; a <= 8; a++)
            for (int b = 0; a + b <= 8; b++) {
                const float u = (float(a) + .1f) / 8.3f, v = (float(b) + .1f) / 8.3f, w = 1 - u - v;
                const float x = (t[0][0] * w + t[1][0] * u + t[2][0] * v + kSpan / 2) * g, z = (t[0][2] * w + t[1][2] * u + t[2][2] * v - nose) * g;
                looked++;
                if (x < 0 || z < 0 || x >= kGrid || z >= kGrid) continue;
                const size_t at = size_t(z) * kGrid + size_t(x);
                if (covered[at] && std::abs(t[0][1] * w + t[1][1] * u + t[2][1] * v - height[at]) < .012f) inside++;
            }
        return up < .55f ? inside * 3 > looked : inside > 0;
    }
};

// The cheapest path over `cost` (rows x columns) that moves at most one column per row.
inline std::vector<int> Path(const std::vector<float>& cost, int rows, int columns) {
    std::vector<float> sum = cost;
    for (int y = 1; y < rows; y++)
        for (int x = 0; x < columns; x++) {
            float best = 1e30f;
            for (int d = -1; d <= 1; d++)
                if (x + d >= 0 && x + d < columns) best = std::min(best, sum[size_t((y - 1) * columns + x + d)] + (d ? .04f : 0.f));
            sum[size_t(y * columns + x)] += best;
        }
    std::vector<int> path(static_cast<size_t>(rows));
    const auto last = sum.begin() + (rows - 1) * columns;
    path[size_t(rows - 1)] = int(std::min_element(last, last + columns) - last);
    for (int y = rows - 1; y > 0; y--) {
        const int x = path[size_t(y)];
        int best = x;
        for (int d = -1; d <= 1; d++)
            if (x + d >= 0 && x + d < columns && sum[size_t((y - 1) * columns + x + d)] + (d ? .04f : 0.f) < sum[size_t((y - 1) * columns + best)] + (best != x ? .04f : 0.f)) best = x + d;
        path[size_t(y - 1)] = best;
    }
    return path;
}

inline bool Vivid(const std::array<uint8_t, 3>& c) { return std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]}) > 60; }

// nullopt: a body without a bonnet of its own (a cab over the front axle, a formula car).
inline std::optional<Hood> Find(const std::vector<Triangle>& triangles, const Sampler& sample) {
    constexpr int N = kGrid, C = N / 2;
    const float g = N / kSpan;
    Hood hood;
    float nose = 1e9f;
    for (const Triangle& t : triangles) for (const auto& p : t.pos) nose = std::min(nose, p[2]);
    hood.nose = nose;
    hood.height.assign(N * N, -1e9f);
    std::vector<float> luma(N * N), slope(N * N);
    std::vector<std::array<uint8_t, 3>> colour(N * N);
    std::vector<uint8_t> fixed(N * N), glass(N * N);
    // 1. The car from above.
    for (size_t i = 0; i < triangles.size(); i++) {
        const auto& p = triangles[i].pos;
        float x[3], z[3];
        for (int k = 0; k < 3; k++) x[k] = (p[size_t(k)][0] + kSpan / 2) * g, z[k] = (p[size_t(k)][2] - nose) * g;
        const float d = (x[1] - x[0]) * (z[2] - z[0]) - (x[2] - x[0]) * (z[1] - z[0]);
        if (std::abs(d) < 1e-6f) continue;
        std::array<float, 3> e{}, f{};
        for (size_t k = 0; k < 3; k++) e[k] = p[1][k] - p[0][k], f[k] = p[2][k] - p[0][k];
        const float nx = e[1] * f[2] - e[2] * f[1], ny = e[2] * f[0] - e[0] * f[2], nz = e[0] * f[1] - e[1] * f[0];
        const float up = std::abs(ny) / std::max(1e-12f, std::sqrt(nx * nx + ny * ny + nz * nz));
        const int z0 = std::max(0, int(std::min({z[0], z[1], z[2]}))), z1 = std::min(N - 1, int(std::max({z[0], z[1], z[2]})));
        const int x0 = std::max(0, int(std::min({x[0], x[1], x[2]}))), x1 = std::min(N - 1, int(std::max({x[0], x[1], x[2]})));
        for (int r = z0; r <= z1; r++)
            for (int c = x0; c <= x1; c++) {
                const float px = float(c) + .5f - x[0], pz = float(r) + .5f - z[0];
                const float b = (px * (z[2] - z[0]) - (x[2] - x[0]) * pz) / d, q = ((x[1] - x[0]) * pz - px * (z[1] - z[0])) / d;
                if (b < 0 || q < 0 || b + q > 1) continue;
                const float h = p[0][1] + b * e[1] + q * f[1];
                const size_t at = size_t(r * N + c);
                if (h < hood.height[at] - 1e-4f) continue;
                const Sample s = sample(i, b, q);
                if (s.rgba[3] < 128) continue;
                hood.height[at] = h, slope[at] = up, fixed[at] = s.fixed, glass[at] = s.glass;
                colour[at] = {s.rgba[0], s.rgba[1], s.rgba[2]};
                luma[at] = .3f * s.rgba[0] + .59f * s.rgba[1] + .11f * s.rgba[2];
            }
    }
    // 2. The windscreen: along the middle, the last flat place before the climb to the roof.
    std::array<float, N> middle{};
    for (int r = 0; r < N; r++) {
        std::vector<float> row;
        for (int c = C - 20; c < C + 20; c++) row.push_back(hood.height[size_t(r * N + c)]);
        std::nth_element(row.begin(), row.begin() + 20, row.end());
        middle[size_t(r)] = row[20];
    }
    const auto climb = [&](int r) { return middle[size_t(r)] > -1 && middle[size_t(r + 8)] > -1 ? middle[size_t(r + 8)] - middle[size_t(r)] : 0.f; };
    const int from = int(.38f * g);
    const float roof = *std::max_element(middle.begin() + from, middle.end());
    int top = from;
    while (top < N - 9 && middle[size_t(top)] < roof - .04f) top++;
    int screen = from;
    for (int r = from; r < top; r++) if (climb(r) > climb(screen)) screen = r;
    const float steep = climb(screen);
    if (steep < .012f) return std::nullopt;
    // The glass is dark in every paint. Where the paint is told apart from it, the glass's own lower edge counts; the
    // climb alone is for the few cars in one near-black paint.
    int known = 0, bodies = 0, vivid = 0;
    float light = 0;
    for (int r = int(.15f * g); r < from + 8; r++)
        for (const int c : {C - 12, C - 7, C + 7, C + 12}) if (const size_t at = size_t(r * N + c); hood.height[at] > -1) bodies++, known += !fixed[at], vivid += Vivid(colour[at]), light += luma[at];
    const bool told = known * 2 > bodies, brightCar = bodies && (vivid * 2 > bodies || light / float(bodies) > 62);
    const auto glassy = [&](size_t at) { return glass[at] || (told && fixed[at] && luma[at] < 60) || (brightCar && luma[at] < 45 && !Vivid(colour[at])); };
    int glassAt = -1, glassLong = 0, lastAt = -1, lastLong = 0;
    if (told || brightCar || std::find(glass.begin(), glass.end(), 1) != glass.end())
        for (int r = from - int(.1f * g), start = -1; r <= N; r++) {
            int votes = 0;
            if (r < N) for (const int c : {C - 12, C - 7, C + 7, C + 12}) if (const size_t at = size_t(r * N + c); hood.height[at] > -1 && glassy(at)) votes++;
            if (votes >= 3) { if (start < 0) start = r; }
            else if (start >= 0) {
                if (start < top && r - start > glassLong && climb(std::min(N - 9, (start + r) / 2)) > .004f) {
                    // a sun strip across the glass: what lies in front of it is the longer part's beginning
                    const bool strip = lastAt >= 0 && lastLong > int(.25f * g) && start - lastAt - lastLong < int(.16f * g) && climb(lastAt + lastLong / 2) > .04f;
                    glassLong = r - start, glassAt = strip ? lastAt : start;
                }
                lastAt = start, lastLong = r - start;
                start = -1;
            }
        }
    if (glassLong > int(.2f * g)) screen = glassAt;
    else while (screen > from && climb(screen - 1) > steep * .5f) screen--;
    if (screen < int(.36f * g)) return std::nullopt;
    // The windscreen's lower edge is curved: per column the same search near the middle's place.
    const auto glazed = [&](int r, int c) { return hood.height[size_t(r * N + c)] < -1 || glassy(size_t(r * N + c)); };
    const auto glassRows = [&](int r, int c) { // of the 16 rows from here; a row of dark vents ends in paint again
        int rows = 0;
        for (int k = 0; k < 16; k++) rows += glazed(std::min(N - 1, r + k), c);
        return glazed(r, c) && glazed(r + 4, c) ? rows : 0;
    };
    std::array<int, N> back{};
    for (int c = 0; c < N; c++) {
        const int near = std::max(1, screen - 26), far = std::min(N - 9, screen + 40);
        int r = near;
        if (glassAt >= 0 && glassLong > int(.2f * g)) {
            int most = near; // without a clear start of the glass: where most of it follows
            for (; r < far && glassRows(r, c) < 12; r++) if (glassRows(r, c) > glassRows(most, c)) most = r;
            if (r == far && glassRows(most, c)) r = most;
        } else
            for (; r < far; r++) if (const float a = hood.height[size_t(r * N + c)], b = hood.height[size_t((r + 8) * N + c)]; a > -1 && b > -1 && b - a > steep * .55f) break;
        back[size_t(c)] = std::max(near, std::min(r, far - 1));
    }
    // 3. The paint: the usual colour of the flat part.
    std::vector<size_t> flat;
    for (int r = int(.25f * g); r < screen - 6; r++)
        for (int c = C - 60; c < C + 60; c++) if (const size_t at = size_t(r * N + c); hood.height[at] > -1 && slope[at] > .8f && !fixed[at]) flat.push_back(at);
    if (flat.size() < 400) {
        flat.clear();
        for (int r = int(.25f * g); r < screen - 6; r++)
            for (int c = C - 60; c < C + 60; c++) if (const size_t at = size_t(r * N + c); hood.height[at] > -1 && slope[at] > .8f) flat.push_back(at);
    }
    if (flat.size() < 400) return std::nullopt;
    std::nth_element(flat.begin(), flat.begin() + ptrdiff_t(flat.size() / 2), flat.end(), [&](size_t a, size_t b) { return luma[a] < luma[b]; });
    const size_t usual = flat[flat.size() / 2];
    const auto base = colour[usual];
    const float bright = luma[usual];
    const auto painted = [&](size_t at) {
        if (hood.height[at] < -1) return false;
        if (fixed[at] || glass[at]) return false;
        const float k = std::max(.25f, (luma[at] + 6) / (bright + 6));
        float off = 0;
        for (size_t i = 0; i < 3; i++) off = std::max(off, std::abs(float(colour[at][i]) - float(base[i]) * k));
        return k > .55f && off < 30;
    };
    // 4. The panel gaps: thin dark lines. Both halves of the car count together.
    const auto dark = [&](int r, int c, bool across) { // 0..1, darker than what lies 3 cells to either side
        float line = 0;
        for (const int side : {c, N - 1 - c}) {
            const int s = across ? 3 * N : 3;
            const int at = r * N + side;
            if (at - s < 0 || at + s >= N * N) return 0.f;
            if (hood.height[size_t(at - s)] < -1 || hood.height[size_t(at + s)] < -1) return 0.f;
            const float around = std::min(luma[size_t(at - s)], luma[size_t(at + s)]);
            line += std::clamp((around - luma[size_t(at)]) / (bright * .25f + 6), 0.f, 1.f) / 2;
        }
        return line;
    };
    const int first = std::min(int(.22f * g), screen / 3), rows = screen - first;
    std::vector<int> half(N, 0); // the width of the flat part per row
    for (int r = 0; r < N; r++) {
        int c = C;
        while (c < N - 1 && hood.height[size_t(r * N + c + 1)] > -1 && (slope[size_t(r * N + c + 1)] > .72f || slope[size_t(r * N + std::min(N - 1, c + 4))] > .72f)) c++;
        half[size_t(r)] = c - C;
    }
    const int columns = N - C;
    std::vector<float> cost(size_t(rows * columns), 4.f);
    for (int y = 0; y < rows; y++) {
        const int r = first + y, wide = std::max(30, half[size_t(r)]);
        for (int x = int(float(wide) * .5f); x < std::min(columns, wide + 2); x++) // without a gap: near the outer edge
            cost[size_t(y * columns + x)] = 1.02f - dark(r, C + x, false) + .35f * std::abs(float(x) / float(wide) - .86f);
    }
    std::vector<int> sides = Path(cost, rows, columns);
    for (int y = 0; y < rows; y++) hood.gap += dark(first + y, C + sides[size_t(y)], false) / float(rows);
    { // no single steps in the edge
        const std::vector<int> raw = sides;
        for (int y = 0; y < rows; y++) {
            int sum = 0;
            for (int d = -3; d <= 3; d++) sum += raw[size_t(std::clamp(y + d, 0, rows - 1))];
            sides[size_t(y)] = (sum + 3) / 7;
        }
    }
    std::array<int, N> edge{};
    for (int r = 0; r < N; r++) edge[size_t(r)] = sides[size_t(std::clamp(r - first, 0, rows - 1))];
    // The front gap, column by column from the middle outwards.
    const int depth = std::min(int(.55f * g), screen / 2), wide = edge[size_t(first)] + 1;
    std::vector<int> start(size_t(depth), 0);
    std::vector<float> front(size_t(wide * depth), 4.f);
    for (int x = 0; x < wide; x++) {
        int skin = 0; // the first row where the body faces up
        for (int r = 0, up = 0; r < depth && up < 5; r++) {
            const auto flatAt = [&](int c) { const size_t at = size_t(r * N + c); return hood.height[at] > -1 && slope[at] > .55f; };
            up = flatAt(C + x) && flatAt(C - 1 - x) ? up + 1 : 0;
            skin = r + 1 - up;
        }
        for (int r = 0; r < depth; r++)
            front[size_t(x * depth + r)] = (r < skin ? 2.5f : 1.02f) - dark(r, C + x, true) + 1.2f * float(std::abs(r - skin)) / float(depth);
    }
    const std::vector<int> ahead = Path(front, wide, depth);
    // 5. Inside the outline: everything but lamps and grilles that reach in from the edge.
    std::vector<uint8_t> inside(N * N);
    for (int r = 0; r < screen + 40 && r < N; r++)
        for (int x = 0; x < columns; x++)
            for (const int c : {C + x, C - 1 - x})
                if (const size_t at = size_t(r * N + c); x < edge[size_t(r)] && r > ahead[size_t(std::min(x, wide - 1))] && r < back[size_t(c)] - 1 && hood.height[at] > -1 && slope[at] > .5f) inside[at] = 1;
    std::vector<uint8_t> seen(N * N);
    for (size_t from = 0; from < inside.size(); from++) {
        if (!inside[from] || seen[from] || painted(from)) continue;
        std::vector<size_t> part{from};
        seen[from] = 1;
        bool rim = false;
        int low = N, high = 0;
        float light = 0;
        for (size_t i = 0; i < part.size(); i++) {
            const size_t at = part[i];
            low = std::min(low, int(at) / N), high = std::max(high, int(at) / N), light += luma[at];
            for (const int d : {-1, 1, -N, N}) {
                const size_t to = size_t(int(at) + d);
                if (to >= inside.size()) continue;
                if (!inside[to]) rim = rim || !painted(to);
                else if (!seen[to] && !painted(to)) seen[to] = 1, part.push_back(to);
            }
        }
        // A stripe along the whole bonnet belongs to it, a lamp or grille in a corner does not.
        if (rim && part.size() > 40 && high - low < (screen * 6) / 10) for (const size_t at : part) inside[at] = 0;
    }
    // A clean outline: every cell goes with most of its neighbours, and only the one large piece counts.
    for (int pass = 0; pass < 3; pass++) {
        const std::vector<uint8_t> was = inside;
        for (int r = 2; r < N - 2; r++)
            for (int c = 2; c < N - 2; c++) {
                const size_t at = size_t(r * N + c);
                int near = 0;
                for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) near += was[size_t(int(at) + y * N + x)];
                inside[at] = near >= 13 && hood.height[at] > -1;
            }
    }
    std::fill(seen.begin(), seen.end(), uint8_t(0));
    std::vector<size_t> largest;
    for (size_t from = 0; from < inside.size(); from++) {
        if (!inside[from] || seen[from]) continue;
        std::vector<size_t> part{from};
        seen[from] = 1;
        for (size_t i = 0; i < part.size(); i++)
            for (const int d : {-1, 1, -N, N})
                if (const size_t to = size_t(int(part[i]) + d); to < inside.size() && inside[to] && !seen[to]) seen[to] = 1, part.push_back(to);
        if (part.size() > largest.size()) largest = std::move(part);
    }
    std::fill(inside.begin(), inside.end(), uint8_t(0));
    for (const size_t at : largest) inside[at] = 1;
    hood.covered = inside;
    hood.area = float(std::accumulate(inside.begin(), inside.end(), 0)) / (g * g);
    if (hood.area < .25f) return std::nullopt;
    // 6. The weave: 2/2 twill, darkened where the car's texture is darker than its paint.
    int x0 = N, x1 = 0, z0 = N, z1 = 0;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) if (inside[size_t(r * N + c)]) x0 = std::min(x0, c), x1 = std::max(x1, c), z0 = std::min(z0, r), z1 = std::max(z1, r);
    // A clear border, so that corners past the picture stay clear when the texture repeats its edge.
    x0 = std::max(0, x0 - 2), z0 = std::max(0, z0 - 2), x1 = std::min(N - 1, x1 + 2), z1 = std::min(N - 1, z1 + 2);
    constexpr int kFine = kSide / kGrid;
    hood.left = x0 * kFine, hood.front = z0 * kFine, hood.width = (x1 - x0 + 1) * kFine, hood.depth = (z1 - z0 + 1) * kFine;
    hood.texels.assign(size_t(hood.width) * size_t(hood.depth), 0);
    const auto cell = [&](int r, int c) { return size_t(std::clamp(r, 0, N - 1) * N + std::clamp(c, 0, N - 1)); };
    for (int y = hood.front; y < hood.front + hood.depth; y++)
        for (int x = hood.left; x < hood.left + hood.width; x++) {
            const float r = (float(y) + .5f) * N / kSide - .5f, c = (float(x) + .5f) * N / kSide - .5f;
            const int r0 = int(std::floor(r)), c0 = int(std::floor(c));
            float in = 0, shade = 0, weight = 0;
            for (int k = 0; k < 4; k++) {
                const size_t at = cell(r0 + (k >> 1), c0 + (k & 1));
                const float w = (k >> 1 ? r - float(r0) : 1 - r + float(r0)) * (k & 1 ? c - float(c0) : 1 - c + float(c0));
                if (inside[at]) in += w, weight += w, shade += w * std::clamp(fixed[at] && (luma[at] > bright * .5f || Vivid(colour[at])) ? 1.f : (luma[at] + 8) / (bright + 8), .3f, 1.15f);
            }
            if (in < .5f) continue;
            const float weave = ((x / 3 + y / 3) % 4 < 2 ? 46.f : 26.f) * shade / weight;
            const auto put = [&](float k) { return uint32_t(std::clamp(weave * k, 0.f, 255.f)); };
            hood.texels[size_t(y - hood.front) * size_t(hood.width) + size_t(x - hood.left)] = put(1.f) | put(1.02f) << 8 | put(1.06f) << 16 | 0xFF000000u;
        }
    return hood;
}

// A body that names its bonnet itself (a material called "bonnet..."): exactly those triangles, whatever the rest looks like.
inline std::optional<Hood> FromPanel(const std::vector<Triangle>& body, const std::vector<Triangle>& panel) {
    constexpr int N = kGrid, kFine = kSide / kGrid;
    const float g = N / kSpan;
    Hood hood;
    hood.nose = 1e9f;
    for (const Triangle& t : body) for (const auto& p : t.pos) hood.nose = std::min(hood.nose, p[2]);
    hood.height.assign(N * N, -1e9f), hood.covered.assign(N * N, 0);
    for (const Triangle& t : panel) {
        const auto& p = t.pos;
        std::array<float, 3> x{}, z{};
        for (size_t k = 0; k < 3; k++) x[k] = (p[k][0] + kSpan / 2) * g, z[k] = (p[k][2] - hood.nose) * g;
        const float d = (x[1] - x[0]) * (z[2] - z[0]) - (x[2] - x[0]) * (z[1] - z[0]);
        if (std::abs(d) < 1e-6f) continue;
        for (int r = std::max(0, int(std::min({z[0], z[1], z[2]}))); r <= std::min(N - 1, int(std::max({z[0], z[1], z[2]}))); r++)
            for (int c = std::max(0, int(std::min({x[0], x[1], x[2]}))); c <= std::min(N - 1, int(std::max({x[0], x[1], x[2]}))); c++) {
                const float px = float(c) + .5f - x[0], pz = float(r) + .5f - z[0];
                const float b = (px * (z[2] - z[0]) - (x[2] - x[0]) * pz) / d, q = ((x[1] - x[0]) * pz - px * (z[1] - z[0])) / d;
                if (b < 0 || q < 0 || b + q > 1) continue;
                const size_t at = size_t(r * N + c);
                hood.height[at] = std::max(hood.height[at], p[0][1] + b * (p[1][1] - p[0][1]) + q * (p[2][1] - p[0][1])), hood.covered[at] = 1;
            }
    }
    hood.area = float(std::accumulate(hood.covered.begin(), hood.covered.end(), 0)) / (g * g);
    if (hood.area < .25f) return std::nullopt;
    int x0 = N, x1 = 0, z0 = N, z1 = 0;
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) if (hood.covered[size_t(r * N + c)]) x0 = std::min(x0, c), x1 = std::max(x1, c), z0 = std::min(z0, r), z1 = std::max(z1, r);
    // The triangles make the outline, so the weave fills the whole picture and a little more.
    x0 = std::max(0, x0 - 2), z0 = std::max(0, z0 - 2), x1 = std::min(N - 1, x1 + 2), z1 = std::min(N - 1, z1 + 2);
    hood.left = x0 * kFine, hood.front = z0 * kFine, hood.width = (x1 - x0 + 1) * kFine, hood.depth = (z1 - z0 + 1) * kFine;
    for (int y = hood.front; y < hood.front + hood.depth; y++)
        for (int x = hood.left; x < hood.left + hood.width; x++) {
            const float weave = (x / 3 + y / 3) % 4 < 2 ? 46.f : 26.f;
            hood.texels.push_back(uint32_t(weave) | uint32_t(weave * 1.02f) << 8 | uint32_t(weave * 1.06f) << 16 | 0xFF000000u);
        }
    return hood;
}

} // namespace gt2::carbon
