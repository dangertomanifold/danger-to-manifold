#include "gt2view/period_gauges.h"
#include "gt2formats/units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <tuple>

#include "gt2formats/png_reader.h"
#include "gt2view/period_gauge_font.h"
#include "gt2view/race_gauges.h"

namespace gt2view::period {
namespace {
constexpr double kDeg = 57.29577951308232, kCap = 48; // the height of a capital in the glyphs
struct Rgb { double r, g, b; };
Rgb Mix(Rgb a, Rgb b, double t) { t = std::clamp(t, 0., 1.); return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
Rgb Mul(Rgb a, double k) { return {a.r * k, a.g * k, a.b * k}; }


struct Font {
    struct Glyph { std::vector<uint8_t> px; int w = 0, h = 0, x0 = 0, y0 = 0; double advance = 0; };
    const period_font::Font& baked;
    const period_font::Font* more = nullptr;
    std::map<int, Glyph> glyphs{};
    const Glyph& Get(int c) {
        auto [it, fresh] = glyphs.try_emplace(c);
        if (fresh) for (const auto* part : {&baked, more})
            for (int i = 0; part && i < part->count; i++)
                if (const auto& from = part->glyphs[i]; from.code == char(c)) {
                    Glyph& g = it->second;
                    g.w = from.width, g.h = from.height, g.x0 = from.left, g.y0 = from.top - int(kCap), g.advance = double(from.advance);
                    for (int k = 0; k < g.w * g.h; k++) { const char h = part->coverage[from.offset + uint32_t(k)]; g.px.push_back(uint8_t((h <= '9' ? h - '0' : h - 'a' + 10) * 17)); }
                }
        return it->second;
    }
};
struct Fonts { Font geo{period_font::kGeo}, wide{period_font::kWide, &period_font::kWideMore}, sans{period_font::kSans, &period_font::kSansMore}, din{period_font::kDin, &period_font::kDinMore}, ital{period_font::kItal}; };
struct Dials { double speedTop, rpmTop, redRpm; bool metric; int unit; };
constexpr const char* kUnitNames[] = {"", "l/100 km", "UK mpg", "US mpg"};
constexpr double kMilesPerKm = 1 / 1.609344;
struct Painter { // premultiplied floats
    int w, h; double k, ox = 0, oy = 0, lean = 0, stretch = 1; std::vector<std::array<float, 4>> px;
    Painter(int w_, int h_, double k_ = 1) : w(w_), h(h_), k(k_), px(size_t(w_) * size_t(h_)) {}
    template <class D, class C> void Shape(double x0, double y0, double x1, double y1, D dist, C colour, double alpha = 1) {
        const int X0 = std::max(0, int(std::floor((x0 + ox) * k - 1))), X1 = std::min(w - 1, int(std::ceil((x1 + ox) * k + 1)));
        const int Y0 = std::max(0, int(std::floor((y0 + oy) * k - 1))), Y1 = std::min(h - 1, int(std::ceil((y1 + oy) * k + 1)));
        for (int j = Y0; j <= Y1; j++) for (int i = X0; i <= X1; i++) {
            const double x = (i + .5) / k - ox, y = (j + .5) / k - oy, a = std::clamp(.5 - dist(x, y) * k, 0., 1.) * alpha;
            if (a > 0) Over(px[size_t(j) * w + i], colour(x, y), a);
        }
    }
    static void Over(std::array<float, 4>& p, Rgb c, double a) {
        const float q = float(1 - a); p = {float(c.r * a) + p[0] * q, float(c.g * a) + p[1] * q, float(c.b * a) + p[2] * q, float(a) + p[3] * q};
    }
    template <class C> void Ring(double cx, double cy, double r0, double r1, C colour, double alpha = 1) {
        Shape(cx - r1, cy - r1, cx + r1, cy + r1, [&](double x, double y) { const double r = std::hypot(x - cx, y - cy); return std::max(r - r1, r0 > 0 ? r0 - r : -1e9); }, colour, alpha);
    }
    void Ring(double cx, double cy, double r0, double r1, Rgb c, double alpha = 1) { Ring(cx, cy, r0, r1, [=](double, double) { return c; }, alpha); }
    void Arc(double cx, double cy, double r0, double r1, double a0, double a1, Rgb c, double alpha = 1) { // clockwise from the top
        const double mid = (a0 + a1) / 2, half = (a1 - a0) / 2;
        Shape(cx - r1, cy - r1, cx + r1, cy + r1, [&](double x, double y) {
            const double r = std::hypot(x - cx, y - cy); double a = std::atan2(x - cx, cy - y) * kDeg - mid; a -= 360 * std::round(a / 360);
            return std::max({r - r1, r0 - r, (std::abs(a) - half) / kDeg * r});
        }, [=](double, double) { return c; }, alpha);
    }
    void Quad(const std::array<std::array<double, 2>, 4>& q, Rgb c, double alpha = 1) { // convex, clockwise
        double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; for (auto& v : q) x0 = std::min(x0, v[0]), x1 = std::max(x1, v[0]), y0 = std::min(y0, v[1]), y1 = std::max(y1, v[1]);
        Shape(x0, y0, x1, y1, [&](double x, double y) {
            double d = -1e9;
            for (int i = 0; i < 4; i++) {
                const auto &a = q[i], &b = q[(i + 1) % 4]; const double ex = b[0] - a[0], ey = b[1] - a[1], l = std::hypot(ex, ey);
                if (l > 1e-6) d = std::max(d, ((x - a[0]) * ey - (y - a[1]) * ex) / l);
            }
            return d;
        }, [=](double, double) { return c; }, alpha);
    }
    void Spoke(double cx, double cy, double a, double r0, double r1, double w0, double w1, Rgb c, double alpha = 1) { // ticks and needles
        const double s = std::sin(a / kDeg), t = -std::cos(a / kDeg), nx = -t, ny = s;
        Quad({{{cx + s * r0 - nx * w0 / 2, cy + t * r0 - ny * w0 / 2}, {cx + s * r1 - nx * w1 / 2, cy + t * r1 - ny * w1 / 2}, {cx + s * r1 + nx * w1 / 2, cy + t * r1 + ny * w1 / 2}, {cx + s * r0 + nx * w0 / 2, cy + t * r0 + ny * w0 / 2}}}, c, alpha);
    }
    template <class C> void Box(double x, double y, double bw, double bh, double r, C colour, double alpha = 1) {
        Shape(x, y, x + bw, y + bh, [&](double X, double Y) {
            const double dx = std::abs(X - x - bw / 2) - bw / 2 + r, dy = std::abs(Y - y - bh / 2) - bh / 2 + r;
            return std::hypot(std::max(dx, 0.), std::max(dy, 0.)) + std::min(std::max(dx, dy), 0.) - r;
        }, colour, alpha);
    }
    void Box(double x, double y, double bw, double bh, double r, Rgb c, double alpha = 1) { Box(x, y, bw, bh, r, [=](double, double) { return c; }, alpha); }
    static double Sample(const Font::Glyph& g, double u, double v) { // bilinear, in the bitmap's texels
        u -= .5, v -= .5; const int i = int(std::floor(u)), j = int(std::floor(v)); const double fu = u - i, fv = v - j;
        auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= g.w || y >= g.h ? 0. : g.px[size_t(y) * g.w + x] / 255.; };
        return (at(i, j) * (1 - fu) + at(i + 1, j) * fu) * (1 - fv) + (at(i, j + 1) * (1 - fu) + at(i + 1, j + 1) * fu) * fv;
    }
    static double Width(Font& f, const std::string& s, double cap, double track = 0) { double n = 0; for (unsigned char c : s) n += f.Get(c).advance * cap / kCap + track; return n - track; }
    void Text(Font& f, double cx, double cy, double cap, const std::string& s, Rgb c, double alpha = 1, double track = 0) { // centred
        double x = cx - Width(f, s, cap, track) / 2 * stretch; const double m = kCap / cap, base = cy + cap / 2, slip = std::abs(lean) * cap;
        constexpr int n = 3; // samples across
        for (unsigned char ch : s) {
            const auto& g = f.Get(ch); const double gx = x + g.x0 / m * stretch, gy = base + g.y0 / m;
            for (int j = std::max(0, int((gy + oy) * k) - 1); j <= std::min(h - 1, int((gy + g.h / m + oy) * k) + 1); j++)
                for (int i = std::max(0, int((gx - slip + ox) * k) - 1); i <= std::min(w - 1, int((gx + g.w / m * stretch + slip + ox) * k) + 1); i++) {
                    double a = 0; for (int q = 0; q < n * n; q++) { const double Y = (j + (q / n + .5) / n) / k - oy; a += Sample(g, ((i + (q % n + .5) / n) / k - ox - gx - lean * (cy - Y)) * m / stretch, (Y - gy) * m); }
                    if (a > 0) Over(px[size_t(j) * w + i], c, a / (n * n) * alpha);
                }
            x += (g.advance / m + track) * stretch;
        }
    }
    // Letters round a dial: at `a` degrees on the radius r, their feet to the centre, or their heads with `inward`.
    void Turned(Font& f, double cx, double cy, double a, double r, double cap, const std::string& s, Rgb c, bool inward = false) {
        Painter flat(int(std::ceil(Width(f, s, cap) * 2)) + 12, int(cap * 4) + 12, 2);
        flat.Text(f, flat.w / 4., flat.h / 4., cap, s, {1, 1, 1});
        const double turn = (a + (inward ? 180 : 0)) / kDeg, si = std::sin(turn), co = std::cos(turn), x0 = cx + std::sin(a / kDeg) * r, y0 = cy - std::cos(a / kDeg) * r, reach = std::hypot(flat.w, flat.h) / 4;
        for (int j = std::max(0, int((y0 - reach + oy) * k)); j <= std::min(h - 1, int((y0 + reach + oy) * k)); j++) for (int i = std::max(0, int((x0 - reach + ox) * k)); i <= std::min(w - 1, int((x0 + reach + ox) * k)); i++) {
            double sum = 0;
            for (int q = 0; q < 4; q++) {
                const double x = (i + (q % 2 + .5) / 2) / k - ox - x0, y = (j + (q / 2 + .5) / 2) / k - oy - y0, u = (x * co + y * si) * 2 + flat.w / 2. - .5, v = (y * co - x * si) * 2 + flat.h / 2. - .5;
                const int U = int(std::floor(u)), V = int(std::floor(v));
                if (U >= 0 && V >= 0 && U + 1 < flat.w && V + 1 < flat.h) for (int n = 0; n < 4; n++) sum += double(flat.px[size_t(V + n / 2) * size_t(flat.w) + size_t(U + n % 2)][3]) * (n % 2 ? u - U : 1 - u + U) * (n / 2 ? v - V : 1 - v + V);
            }
            if (sum > 0) Over(px[size_t(j) * w + i], c, sum / 4);
        }
    }
    void Radial(Font& f, double cx, double cy, double a, double r, double cap, const std::string& s, Rgb c) { Text(f, cx + std::sin(a / kDeg) * r, cy - std::cos(a / kDeg) * r, cap, s, c); }
    void Bloom(double radius, double gain) { // light spilling round everything drawn on this layer
        auto b = px; const int r = std::max(1, int(radius * k));
        for (int pass = 0; pass < 4; pass++) {
            auto t = b; const bool across = pass % 2 == 0; const int n = across ? w : h, m = across ? h : w;
            for (int l = 0; l < m; l++) {
                auto at = [&](int i) -> std::array<float, 4>& { return across ? b[size_t(l) * w + i] : b[size_t(i) * w + l]; };
                std::array<double, 4> sum{};
                for (int i = -r; i < n; i++) {
                    if (i + r < n) for (int q = 0; q < 4; q++) sum[q] += at(i + r)[q];
                    if (i - r - 1 >= 0) for (int q = 0; q < 4; q++) sum[q] -= at(i - r - 1)[q];
                    if (i >= 0) for (int q = 0; q < 4; q++) (across ? t[size_t(l) * w + i] : t[size_t(i) * w + l])[q] = float(sum[q] / (2 * r + 1));
                }
            }
            b.swap(t);
        }
        for (size_t i = 0; i < px.size(); i++) for (int q = 0; q < 3; q++) px[i][q] += b[i][q] * float(gain);
    }
    void Put(const Painter& o, int x, int y) {
        for (int j = 0; j < o.h; j++) for (int i = 0; i < o.w; i++) if (x + i >= 0 && x + i < w && y + j >= 0 && y + j < h) {
            auto& d = px[size_t(y + j) * w + x + i]; const auto& s = o.px[size_t(j) * o.w + i];
            for (int q = 0; q < 4; q++) d[q] = s[q] + d[q] * (1 - s[3]);
        }
    }
};


void Seg7(Painter& p, double x, double y, double w, double h, char c, Rgb on, double ghost, double slant = .08) { // top left
    constexpr uint8_t kSeg[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    const int bits = c == '-' ? 0x40 : c == 'N' ? 0x54 : c == 'R' ? 0x50 : c >= '0' && c <= '9' ? kSeg[c - '0'] : 0; const double t = h * .13, g = t * .14, v = h / 2;
    auto bar = [&](int s, double x0, double y0, double x1, double y1) { // a six-sided bar as two quads
        const double a = bits >> s & 1 ? 1 : ghost; if (a <= 0) return;
        auto P = [&](double X, double Y) { return std::array<double, 2>{x + X + (h - Y) * slant, y + Y}; };
        if (y0 == y1) p.Quad({P(x0 + g, y0), P(x0 + g + t / 2, y0 - t / 2), P(x1 - g - t / 2, y0 - t / 2), P(x1 - g, y0)}, on, a), p.Quad({P(x0 + g, y0), P(x1 - g, y0), P(x1 - g - t / 2, y0 + t / 2), P(x0 + g + t / 2, y0 + t / 2)}, on, a);
        else p.Quad({P(x0, y0 + g), P(x0 + t / 2, y0 + g + t / 2), P(x0 + t / 2, y1 - g - t / 2), P(x0, y1 - g)}, on, a), p.Quad({P(x0, y0 + g), P(x0, y1 - g), P(x0 - t / 2, y1 - g - t / 2), P(x0 - t / 2, y0 + g + t / 2)}, on, a);
    };
    const double l = t / 2, r = w - t / 2, u = t / 2, d = h - t / 2;
    bar(0, l, u, r, u), bar(1, r, u, r, v), bar(2, r, v, r, d), bar(3, l, d, r, d), bar(4, l, v, l, d), bar(5, l, u, l, v), bar(6, l, v, r, v);
}


constexpr double kUkMpg = 282.481, kUsMpg = 235.215;
double FootAngle(double litres, int unit) { // as in race_gauges.cpp: from 50 miles per gallon on the left to none on the right
    return 180 + 46 - 92 * std::clamp((50 - (unit == 3 ? kUsMpg : kUkMpg) / std::max(litres, .1)) / 50, 0., 1.);
}
double Turn(double v, double top, double sweep) { return -sweep + 2 * sweep * std::clamp(v / top, 0., 1.02); }
Rgb Chrome(double a, double depth) { // a = degrees from the top, depth 0 outer edge .. 1 inner edge: sky, horizon, ground
    const double s = std::cos((a + 24) / kDeg) * std::cos(depth * 3.14159), band = .5 + .5 * std::sin(a * 3 / kDeg + 1.1) * .35;
    auto step = [](double a, double b, double x) { x = std::clamp((x - a) / (b - a), 0., 1.); return x * x * (3 - 2 * x); };
    const double sky = .6 + .4 * s, ground = .34 + .45 * -s * band, t = step(-.35, .3, s), v = (ground + (sky - ground) * t) * (1 - .45 * std::exp(-std::pow((s + .05) / .16, 2))); return {v * .97, v * .985, v};
}
void Bezel(Painter& p, double cx, double cy, double r0, double r1) {
    p.Ring(cx, cy, r0, r1, [&](double x, double y) { return Chrome(std::atan2(x - cx, cy - y) * kDeg, (r1 - std::hypot(x - cx, y - cy)) / (r1 - r0)); });
    p.Ring(cx, cy, r0 - 2, r0 + .6, Rgb{.02, .02, .02}, .9);
}
void Glass(Painter& p, double cx, double cy, double r, double strength) { // the lamp of the sky in a domed glass
    p.Shape(cx - r, cy - r, cx + r, cy, [&](double x, double y) { return std::max(std::hypot(x - cx, y - cy) - r * .95, r * 1.18 - std::hypot(x - cx - r * .12, y - cy - r * .72)); },
            [](double, double) { return Rgb{1, 1, 1}; }, strength);
}
void Hub(Painter& p, double cx, double cy, double r, Rgb lo, Rgb hi) {
    p.Ring(cx + 3, cy + 5, 0, r + 1, Rgb{0, 0, 0}, .4);
    p.Ring(cx, cy, 0, r, [&](double x, double y) { return Mix(hi, lo, .5 + ((y - cy) * .8 + (x - cx) * .4) / r * .7); });
}


// ---- 60s: chrome bezels, black enamel, thin white needles ----
constexpr Rgb kCream{.95, .92, .82};
constexpr double k60X[] = {212, 788}, k60Y = 250, k60R = 196, k60Sweep = 135;
void Face60(Painter& p, Fonts& F, const Dials& s, double solid) {
    auto dial = [&](double x, double y, double r, double rim) {
        p.Ring(x, y, 0, r - rim, [&](double X, double Y) { const double d = std::hypot(X - x, Y - y) / r; return Mix({.06, .06, .065}, {.012, .012, .014}, d * 1.1); }, solid);
        Bezel(p, x, y, r - rim, r);
        p.Ring(x, y, r - rim - 9, r - rim, Rgb{0, 0, 0}, .45);
    };
    for (double x : k60X) dial(x, k60Y, k60R + 12, 19);
    const double r = k60R - 14;
    const int step = s.speedTop > 260 ? 10 : 5;
    for (int v = 0; v <= s.speedTop; v += step) {
        const double a = Turn(v, s.speedTop, k60Sweep); const bool big = v % (step * 4) == 0, mid = v % (step * 2) == 0;
        p.Spoke(k60X[0], k60Y, a, r - (big ? 24 : mid ? 16 : 9), r, big ? 4.6 : 2.2, big ? 4.6 : 2.2, kCream);
        if (big) p.Radial(F.geo, k60X[0], k60Y, a, r - 46, 20, std::to_string(v), kCream);
    }
    p.Text(F.geo, k60X[0], k60Y + 58, 12, s.metric ? "KM/H" : "MPH", kCream, .9, 3);
    const int top = int(s.rpmTop / 1000), every = top > 12 ? 2 : 1;
    p.Arc(k60X[1], k60Y, r - 12, r, Turn(s.redRpm, s.rpmTop, k60Sweep), k60Sweep, {.78, .09, .06});
    for (int i = 0; i <= top * 5; i++) {
        const double a = Turn(i * 200., s.rpmTop, k60Sweep); const bool big = i % 5 == 0;
        p.Spoke(k60X[1], k60Y, a, r - (big ? 24 : 12), r, big ? 4.6 : 2.2, big ? 4.6 : 2.2, kCream);
        if (big && i / 5 % every == 0) p.Radial(F.geo, k60X[1], k60Y, a, r - 50, 28, std::to_string(i / 5), kCream);
    }
    p.Text(F.geo, k60X[1], k60Y + 58, 12, "RPM", kCream, .9, 3); p.Text(F.geo, k60X[1], k60Y + 82, 11, "x 1000", kCream, .8, 2);
    dial(500, 402, 92, 12); // petrol on the left, water on the right, as one instrument
    for (int side : {-1, 1}) for (int i = 0; i <= 4; i++) {
        const double a = side * (140 - i * 26); p.Spoke(500, 402, a, i % 2 ? 66 : 60, 74, i % 2 ? 2 : 4, i % 2 ? 2 : 4, kCream);
    }
    p.Text(F.geo, 481, 450, 12, "E", kCream); p.Text(F.geo, 470, 366, 12, "F", kCream); p.Text(F.geo, 520, 450, 12, "C", kCream); p.Text(F.geo, 530, 366, 12, "H", kCream);
    dial(500, 98, 58, 9); // the gear, on enamel
}

// ---- 70s: deep tubes, green light, fat orange needles ----
constexpr Rgb kMint{.60, 1, .74}, kTube{1, .42, .06};
constexpr double k70X[] = {208, 792}, k70Y = 256, k70R = 206, k70Sweep = 125;
void Face70(Painter& p, Fonts& F, const Dials& s, double solid) {
    auto tube = [&](double x, double y, double r) { // ridges down to the face; light falls on the lower wall
        const double in = r * .84;
        p.Ring(x, y, 0, r, Rgb{.015, .017, .017}, solid);
        p.Ring(x, y, in, r, [&](double X, double Y) {
            const double d = std::hypot(X - x, Y - y), t = (r - d) / (r - in), low = .5 + .5 * (Y - y) / d, ridge = .5 + .5 * std::cos(t * 5 * 6.2832);
            return Mul(Mix({.10, .105, .105}, {.42, .43, .43}, low * low * (1 - t * .5)), .35 + .65 * ridge);
        });
        p.Ring(x, y, r - 3, r, [&](double, double Y) { return Mul({.8, .82, .82}, .25 + .5 * std::clamp((y - Y) / r + .3, 0., 1.)); });
        for (int i = 0; i < 8; i++) p.Ring(x, y - i * 1.5, in - 2 - i * 2.4, in + 4, Rgb{0, 0, 0}, .10);
    };
    for (double x : k70X) tube(x, k70Y, k70R);
    tube(500, 140, 98), tube(500, 372, 98);
    Painter lit(p.w, p.h, p.k); lit.ox = p.ox, lit.oy = p.oy; const double r = k70R * .84 - 12;
    for (int v = 0; v <= s.speedTop; v += 10) {
        const double a = Turn(v, s.speedTop, k70Sweep); const bool big = v % 20 == 0;
        lit.Spoke(k70X[0], k70Y, a, r - (big ? 22 : 12), r, big ? 7 : 3.4, big ? 7 : 3.4, kMint);
        if (v % (s.speedTop > 160 ? 40 : 20) == 0) lit.Radial(F.wide, k70X[0], k70Y, a, r - 46, 16, std::to_string(v), kMint);
    }
    lit.Text(F.wide, k70X[0], k70Y + 56, 11, s.metric ? "km/h" : "mph", kMint);
    lit.Arc(k70X[1], k70Y, r - 9, r, Turn(s.redRpm, s.rpmTop, k70Sweep), k70Sweep, {1, .16, .05});
    const int every = s.rpmTop > 12000 ? 2 : 1;
    for (int i = 0; i <= s.rpmTop / 500; i++) {
        const double a = Turn(i * 500., s.rpmTop, k70Sweep); const bool big = i % 2 == 0; const Rgb c = i * 500 >= s.redRpm ? Rgb{1, .2, .07} : kMint;
        lit.Spoke(k70X[1], k70Y, a, r - (big ? 22 : 12), r, big ? 7 : 3.4, big ? 7 : 3.4, c); if (big && i / 2 % every == 0) lit.Radial(F.wide, k70X[1], k70Y, a, r - 46, 25, std::to_string(i / 2), c);
    }
    lit.Text(F.wide, k70X[1], k70Y - 48, 11, "rpm x1000", kMint);
    for (double y : {140., 372.}) for (int i = 0; i <= 4; i++) lit.Spoke(500, y + 22, -56 + i * 28, i % 2 ? 72 : 64, 82, i % 2 ? 3 : 6, i % 2 ? 3 : 6, y > 200 ? (i == 4 ? Rgb{1, .2, .07} : kMint) : i ? kMint : Rgb{1, .2, .07});
    lit.Text(F.wide, 500, 190, 11, "FUEL", kMint), lit.Text(F.wide, 500, 422, 11, "TEMP", kMint);
    lit.Bloom(6, .55); p.Put(lit, 0, 0);
}

// ---- 80s: early digital, everything is lit segments ----
constexpr Rgb kTeal{.05, .86, .80}, kLime{.30, .95, .25}, kAmber{1, .70, .08}, kHot{1, .16, .22};
struct Sweep80 { // the two curved bands: slices of the speed run across, those of the revs run up
    static double SpeedX(double t) { return 74 + 212 * std::pow(t, 1.75); }
    static double SpeedW(double t) { return 38 + 24 * t; }
    static double RevX(double t) { return 672 + 272 * t; }
    static double RevY(double t) { return 432 - 318 * std::sin(std::min(t / .78, 1.) * 1.5708) + (t > .78 ? 250 * std::pow((t - .78) / .22, 1.6) * .42 : 0); }
};
constexpr int kSlices = 40, kBars = 9;
constexpr int kSpeedAt[] = {70, 72}, kRevAt[] = {670, 110}; // the lit bands' corners in the cluster
void Band80(Painter& p, const Dials& s, double light) {
    const double red = s.redRpm / s.rpmTop;
    for (int i = 0; i < kSlices; i++) {
        const double t0 = double(i) / kSlices, t1 = (i + .78) / kSlices;
        const double y0 = 436 - 366 * t0, y1 = 436 - 366 * t1, w0 = Sweep80::SpeedW(t0), w1 = Sweep80::SpeedW(t1), x0 = Sweep80::SpeedX(t0), x1 = Sweep80::SpeedX(t1);
        p.Quad({{{x0, y0}, {x1, y1}, {x1 + w1, y1}, {x0 + w0, y0}}}, Mul(Mix(kLime, kTeal, t0 * 2.2), light));
    }
    for (int i = 0; i < kSlices; i++) {
        const double t0 = double(i) / kSlices, t1 = (i + .78) / kSlices, X0 = Sweep80::RevX(t0), X1 = Sweep80::RevX(t1);
        const double y0 = Sweep80::RevY(t0), y1 = Sweep80::RevY(t1), slope = std::abs(Sweep80::RevY(t0 + .01) - Sweep80::RevY(std::max(0., t0 - .01))) / (272 * .02), th = 40 * std::min(std::sqrt(1 + slope * slope), 2.4);
        const Rgb c = t0 >= red ? kHot : t0 >= red - .16 ? Mix(kLime, kAmber, (t0 - red + .16) / .08) : Mix(kTeal, kLime, t0 * 2.2);
        p.Quad({{{X0, y0}, {X1, y1}, {X1, std::min(y1 + th, 440.)}, {X0, std::min(y0 + th, 440.)}}}, Mul(c, light));
    }
}
void Face80(Painter& p, Fonts& F, const Dials& s, double solid) {
    auto pane = [&](double x, double y, double w, double h) {
        p.Box(x, y, w, h, 14, Rgb{.16, .165, .175}, std::min(1., solid + .1)); p.Box(x + 5, y + 5, w - 10, h - 10, 10, [](double X, double Y) { // the glass and its fine mesh
            const double m = std::fmod(X, 6) < 1 || std::fmod(Y, 6) < 1 ? .035 : .012; return Rgb{m * .8, m, m * 1.15}; }, solid);
    };
    pane(4, 30, 364, 440), pane(378, 30, 254, 352), pane(642, 30, 354, 440);
    Painter lit(p.w, p.h, p.k); lit.ox = p.ox, lit.oy = p.oy; Band80(lit, s, .16);
    const int step = s.speedTop > 260 ? 40 : 20;
    for (int v = 0; v <= s.speedTop; v += step) {
        const double t = v / s.speedTop; lit.Text(F.sans, Sweep80::SpeedX(t) - 31, 436 - 366 * t, 15.5, std::to_string(v), kAmber); lit.Box(Sweep80::SpeedX(t) - 9, 434.5 - 366 * t, 6, 3.4, 0, kAmber);
    }
    for (int i = 1; i <= s.rpmTop / 1000; i += s.rpmTop > 12000 ? 2 : 1) { const double t = i * 1000 / s.rpmTop; if (t < .97) lit.Text(F.sans, 672 + 272 * t - (t < .7 ? 16 : 0), Sweep80::RevY(t) - 22, 19, std::to_string(i), i * 1000 >= s.redRpm ? kHot : kAmber); }
    lit.Text(F.sans, 298, 432, 14, s.metric ? "km/h" : "mph", kTeal), lit.Text(F.sans, 868, 424, 13, "RPM x100", kTeal);
    for (double x : {388., 511.}) lit.Box(x + 1, 45, 110, 200, 9, kAmber), lit.Box(x + 3.2, 47.2, 105.6, 195.6, 7.5, Rgb{.012, .014, .016});
    lit.Text(F.sans, 444, 227, 12, "FUEL", kAmber), lit.Text(F.sans, 567, 227, 12, "TEMP", kAmber);
    lit.Text(F.sans, 426, 63 + 4, 13, "F", kAmber), lit.Text(F.sans, 426, 200, 13, "E", kHot), lit.Text(F.sans, 549, 67, 13, "H", kHot), lit.Text(F.sans, 549, 200, 13, "C", kTeal);
    lit.Text(F.sans, 440, 358, 12, "GEAR", kTeal), lit.Text(F.sans, 561, 358, 12, kUnitNames[s.unit], kTeal);
    lit.Bloom(5, .35); p.Put(lit, 0, 0);
}

// ---- 90s, Bavarian: matt black, white figures, orange-red needles, a lit display ----
constexpr Rgb kPlain{.95, .96, .95}, kSignal{1, .27, .07}, kLcd{1, .56, .12};
constexpr double k36X[] = {318, 682}, k36Y = 226, k36R = 180, k36Sweep = 122;
void Face36(Painter& p, Fonts& F, const Dials& s, double solid) {
    auto dial = [&](double x, double y, double r) { p.Ring(x, y, 0, r, Rgb{.022, .022, .024}, solid); p.Ring(x, y, r - 3.5, r, [&](double, double Y) { return Mul({.5, .5, .52}, .35 + .5 * std::clamp((y - Y) / r * .5 + .5, 0., 1.)); }); };
    dial(74, 392, 74), dial(926, 392, 74); for (double x : k36X) dial(x, k36Y, k36R);
    const double r = k36R - 11;
    const int step = s.speedTop > 260 ? 10 : 5;
    for (int v = 0; v <= s.speedTop; v += step) {
        const double a = Turn(v, s.speedTop, k36Sweep); const bool big = v % (step * 4) == 0, mid = v % (step * 2) == 0;
        p.Spoke(k36X[0], k36Y, a, r - (big ? 22 : mid ? 16 : 9), r, big ? 5 : 2.4, big ? 5 : 2.4, kPlain); if (big) p.Radial(F.sans, k36X[0], k36Y, a, r - 41, 16, std::to_string(v), kPlain);
    }
    p.Text(F.sans, k36X[0], k36Y + 52, 13, s.metric ? "km/h" : "mph", kPlain);
    p.Arc(k36X[1], k36Y, r - 13, r, Turn(s.redRpm, s.rpmTop, k36Sweep), k36Sweep, {.9, .1, .06});
    const int every = s.rpmTop > 12000 ? 2 : 1;
    for (int i = 0; i <= s.rpmTop / 250; i++) {
        const double a = Turn(i * 250., s.rpmTop, k36Sweep); const bool big = i % 4 == 0;
        p.Spoke(k36X[1], k36Y, a, r - (big ? 24 : i % 2 ? 9 : 16), r, big ? 5 : 2.4, big ? 5 : 2.4, i * 250 >= s.redRpm ? Rgb{1, .25, .15} : kPlain); if (big && i / 4 % every == 0) p.Radial(F.sans, k36X[1], k36Y, a, r - 45, 25, std::to_string(i / 4), kPlain);
    }
    p.Text(F.sans, k36X[1], k36Y - 58, 13, "1/min x1000", kPlain);
    if (s.unit) { // the consumption in the foot of the rev counter
        const auto mark = [&](double litres, const char* text) {
            const double a = FootAngle(litres, s.unit);
            p.Spoke(k36X[1], k36Y, a, r - 15, r, 4, 4, kPlain), p.Radial(F.sans, k36X[1], k36Y, a, r - 31, 13, text, kPlain);
        };
        const double gallon = s.unit == 3 ? kUsMpg : kUkMpg;
        if (s.unit == 1) mark(gallon / 50, "6"), mark(10, "10"), mark(20, "20"), mark(1e6, "60");
        else mark(gallon / 50, "50"), mark(gallon / 25, "25"), mark(1e6, "0");
        p.Text(F.sans, k36X[1], k36Y + 84, 10.5, kUnitNames[s.unit], kPlain, .8);
    }
    for (double x : {74., 926.}) { for (int i = 0; i <= 4; i++) p.Spoke(x, 404, -68 + i * 34, i % 2 ? 50 : 44, 58, i % 2 ? 3 : 5.5, i % 2 ? 3 : 5.5, (x < 500 ? i == 0 : i == 4) ? Rgb{1, .2, .1} : kPlain); }
    p.Text(F.sans, 32, 426, 14, "0", kPlain), p.Text(F.sans, 115, 426, 14, "1/1", kPlain), p.Text(F.sans, 886, 426, 14, "C", kPlain), p.Text(F.sans, 966, 426, 14, "H", kPlain);
}

// ---- 90s, Wolfsburg: green light, red needles, drums and a small computer between the dials ----
constexpr Rgb kGreen{.66, .98, .60}, kRedNeedle{1, .13, .09};
constexpr double kVagX[] = {206, 794}, kVagY = 250, kVagR = 200, kVagSweep = 128;
void FaceVag(Painter& p, Fonts& F, const Dials& s, double solid) {
    for (double x : kVagX) { p.Ring(x, kVagY, 0, kVagR, Rgb{.02, .022, .022}, solid); p.Ring(x, kVagY, kVagR - 6, kVagR, [&](double, double Y) { return Mul({.34, .35, .36}, .3 + .7 * std::clamp((kVagY - Y) / kVagR * .5 + .5, 0., 1.)); }); }
    p.Box(414, 44, 172, 412, 18, Rgb{.02, .022, .022}, solid);
    Painter lit(p.w, p.h, p.k); lit.ox = p.ox, lit.oy = p.oy; const double r = kVagR - 15;
    const int step = s.speedTop > 260 ? 20 : 10;
    for (int v = 0; v <= s.speedTop; v += step) {
        const double a = Turn(v, s.speedTop, kVagSweep); const bool big = v % (step * 2) == 0;
        lit.Spoke(kVagX[0], kVagY, a, r - (big ? 26 : 14), r, big ? 7 : 3.6, big ? 7 : 3.6, kGreen); if (big) lit.Radial(F.din, kVagX[0], kVagY, a, r - 47, 22, std::to_string(v), kGreen);
    }
    const double other = s.metric ? 1 / kMilesPerKm : kMilesPerKm; // the inner scale: what the neighbours drive in
    for (int m = s.metric ? 20 : 40; m * other <= s.speedTop; m += s.metric ? 20 : 40) { const double a = Turn(m * other, s.speedTop, kVagSweep); lit.Radial(F.din, kVagX[0], kVagY, a, r - 84, 11.5, std::to_string(m), Mul(kAmber, .9)); }
    lit.Text(F.din, kVagX[0], kVagY + 58, 14, s.metric ? "km/h" : "mph", kGreen); lit.Text(F.din, kVagX[0], kVagY + 78, 10, s.metric ? "mph" : "km/h", Mul(kAmber, .9));
    const int every = s.rpmTop > 12000 ? 2 : 1;
    for (int i = 0; i <= s.rpmTop / 250; i++) {
        const double a = Turn(i * 250., s.rpmTop, kVagSweep); const bool big = i % 4 == 0, red = i * 250 >= s.redRpm;
        lit.Spoke(kVagX[1], kVagY, a, r - (big ? 28 : i % 2 ? 11 : 18), r, big ? 7 : red ? 5.5 : 3, big ? 7 : red ? 5.5 : 3, red ? Rgb{1, .16, .1} : kGreen); if (big && i / 4 % every == 0) lit.Radial(F.din, kVagX[1], kVagY, a, r - 54, 33, std::to_string(i / 4 * 10), red ? Rgb{1, .16, .1} : kGreen);
    }
    lit.Text(F.din, kVagX[1], kVagY + 62, 14, "1/min x100", kGreen);
    for (double y : {146., 280.}) {
        for (int i = 0; i <= 4; i++) lit.Spoke(500, y, -62 + i * 31, i % 2 ? 60 : 53, 68, i % 2 ? 3 : 6, i % 2 ? 3 : 6, (y < 200 ? i == 4 : i == 0) ? Rgb{1, .16, .1} : kGreen);
        lit.Text(F.din, 446, y - 2, 15, y < 200 ? "C" : "0", kGreen), lit.Text(F.din, 554, y - 2, 15, y < 200 ? "H" : "1/1", kGreen);
    }
    lit.Bloom(4, .28); p.Put(lit, 0, 0);
}


// ---- one model: the Italian hatchback and coupe of the 2000s. Three tubes under a hood, red bands, a violet display ----
constexpr double kAlfaX[] = {232, 768}, kAlfaY = 322, kAlfaR = 158, kAlfaSmallX[] = {431, 569}, kAlfaSmallY = 162;
constexpr Rgb kAlfaRed{.84, .16, .12}, kAlfaInk{.933, .925, .91}, kAlfaLit{1, .44, .235};
double AlfaTurn(double v, double top) { return -180 + 270 * std::clamp(v / top, 0., 1.01); } // from the foot to the right
void FaceAlfa(Painter& p, Fonts& F, const Dials& s, double surround) {
    const auto at = [](double x, double y, double a, double r) { return std::array{x + std::sin(a / kDeg) * r, y - std::cos(a / kDeg) * r}; };
    const auto line = [&](double x0, double y0, double x1, double y1, double w, Rgb c) { p.Spoke(x0, y0, std::atan2(x1 - x0, y0 - y1) * kDeg, 0, std::hypot(x1 - x0, y1 - y0), w, w, c); };
    for (const auto& [k, c] : {std::pair{0., Rgb{.26, .247, .24}}, std::pair{3., Rgb{.15, .141, .137}}, std::pair{26., Rgb{.22, .208, .2}}, std::pair{29., Rgb{.074, .07, .07}}}) { // the hood
        for (const auto& [x, y, r] : {std::tuple{203., 306., 200.}, std::tuple{500., 206., 204.}, std::tuple{797., 306., 200.}}) p.Ring(x, y, 0, r - k, c);
        p.Box(203, 200, 594, 306 - k, 0, c);
    }
    for (auto& px : p.px) for (float& v : px) v *= float(surround);
    const auto face = [&](double x, double y, double r) {
        p.Ring(x, y, 0, r + 3, Rgb{.03, .03, .035}), p.Ring(x, y, 0, r, Rgb{.058, .055, .058});
        p.Ring(x, y, r - .5, r + 3, [&](double X, double Y) { return Chrome(std::atan2(X - x, y - Y) * kDeg, std::clamp((r + 3 - std::hypot(X - x, Y - y)) / 3.5, 0., 1.)); });
    };
    const auto ticks = [&](double x, double y, double r, double a0, double a1, int n, int big, double white) { // `white`: the angle from which the band is white with a red line
        const double lo = std::min(a0, a1), hi = std::max(a0, a1);
        p.Arc(x, y, r * .915, r, lo, hi, kAlfaRed);
        if (white < hi) p.Arc(x, y, r * .915, r, white, hi, kAlfaInk), p.Arc(x, y, r * .935, r * .975, white, hi, kAlfaRed);
        for (int i = 0; i <= n; i++) { const bool b = i % big == 0; p.Spoke(x, y, a0 + (a1 - a0) * i / n, r * (b ? .85 : .915), r, b ? 3.2 : 1.3, b ? 3.2 : 1.3, b ? kAlfaInk : Rgb{1, .77, .72}); }
    };
    for (const double x : kAlfaX) face(x, kAlfaY, kAlfaR);
    const int step = s.speedTop > 260 ? 10 : 5, label = s.speedTop > 260 ? 40 : 20;
    ticks(kAlfaX[0], kAlfaY, kAlfaR - 14, -180, 90, int(s.speedTop) / step, 20 / step, 999);
    for (int v = 0; v <= s.speedTop; v += label) { const auto q = at(kAlfaX[0], kAlfaY, AlfaTurn(v, s.speedTop), kAlfaR - (v >= 100 ? 52 : 47)); p.Text(F.ital, q[0], q[1], 14.5, std::to_string(v), kAlfaInk); }
    p.Text(F.ital, kAlfaX[0], kAlfaY - 56, 9.5, s.metric ? "km/h" : "mph", kAlfaInk);
    p.Box(kAlfaX[0] + 26, kAlfaY + 46, 96, 34, 4, Rgb{.23, .21, .24}), p.Box(kAlfaX[0] + 28, kAlfaY + 48, 92, 30, 3, Rgb{.11, .086, .157}); // the odometer's
    p.Text(F.ital, kAlfaX[0] + 74, kAlfaY + 92, 8, s.metric ? "km" : "mi", kAlfaInk);
    const int thousands = int(s.rpmTop / 1000), every = thousands > 12 ? 2 : 1;
    ticks(kAlfaX[1], kAlfaY, kAlfaR - 14, -180, 90, thousands * 5, 5, AlfaTurn(s.redRpm, s.rpmTop));
    for (int v = 0; v <= thousands; v += every) { const auto q = at(kAlfaX[1], kAlfaY, AlfaTurn(v, thousands), kAlfaR - 46); p.Text(F.ital, q[0], q[1], 18, std::to_string(v), kAlfaInk); }
    p.Text(F.ital, kAlfaX[1], kAlfaY - 54, 10, "Giri x 1000", kAlfaInk);
    constexpr const char* kLabels[2][3] = {{"1", "1/2", "0"}, {"130", "90", "50"}};
    for (int i = 0; i < 2; i++) {
        const double x = kAlfaSmallX[i], y = kAlfaSmallY, side = i ? -1 : 1;
        face(x, y, 66), ticks(x, y, 59, 0, 180 * side, 20, 10, 999);
        p.Text(F.ital, x + (i ? 3 : 0), y - 37, 10, kLabels[i][0], kAlfaInk), p.Text(F.ital, x + 36 * side, y, 10, kLabels[i][1], kAlfaInk), p.Text(F.ital, x + (i ? 3 : 0), y + 37, 10, kLabels[i][2], kAlfaInk);
    }
    p.Text(F.ital, 395, 167, 7.4, "Benzina", kAlfaInk), p.Text(F.ital, 606, 167, 7.4, "Acqua\xb0" "C", kAlfaInk);
    p.Box(398, 185, 10, 16, 2, kAlfaInk), p.Box(400, 187, 6, 5, 0, Rgb{.058, .055, .058}); // the pump and its hose
    line(408, 188, 412, 192, 1.6, kAlfaInk), line(412, 191.5, 412, 200, 1.6, kAlfaInk), line(407.5, 200, 412.8, 200, 1.6, kAlfaInk);
    p.Box(599, 183, 3, 14, 1, kAlfaInk), p.Box(602, 185, 5, 2, 0, kAlfaInk), p.Box(602, 190, 5, 2, 0, kAlfaInk); // the thermometer in its water
    for (int j = 0; j < 19; j++) line(591 + j, 201 + 1.5 * std::sin(j * .9), 592.1 + j, 201 + 1.5 * std::sin((j + 1) * .9), 1.7, kAlfaInk);
    for (const double side : {-1., 1.}) { // the indicators, off
        const Rgb off{.26, .25, .235};
        p.Box(side < 0 ? 482 : 508, 239, 10, 10, 0, off);
        const double x = 500 + side * 18, tip = 500 + side * 32;
        if (side > 0) p.Quad({{{x, 233}, {tip, 244}, {tip, 244}, {x, 255}}}, off); else p.Quad({{{x, 255}, {tip, 244}, {tip, 244}, {x, 233}}}, off);
    }
    p.Box(409, 274, 182, 116, 8, Rgb{.19, .18, .19}), p.Box(411, 276, 178, 112, 7, Rgb{.02, .02, .027});
    p.Box(417, 282, 166, 100, 0, [](double, double y) { const double j = y - 282; return Rgb{(44 - j / 6) / 255, (34 - j / 7) / 255, (66 - j / 5) / 255}; });
    p.Text(F.ital, 452, s.unit ? 314 : 332, 10, "Marcia", kAlfaLit);
    if (s.unit) p.Box(425, 346, 150, 1.5, 0, Mul(kAlfaLit, .45)), p.Text(F.ital, 540, 364, 9.5, kUnitNames[s.unit], kAlfaLit);
}

// ---- one model: the Japanese saloon with a chronograph. A silver dial with three small ones, the rev counter and the tank half behind it ----
constexpr double kLexX = 508, kLexY = 268, kLexRevX = 214, kLexRevY = 288, kLexTankX = 828, kLexTankY = 222;
constexpr double kLexSmall[3][2] = {{508, 170}, {608, 268}, {508, 366}}; // consumption, volts, coolant
constexpr Rgb kLexInk{.886, .878, .855}, kLexNeedle{.87, .204, .133}, kLexLcd{.69, .682, .588}, kLexLcdInk{.115, .115, .095};
double LexSpeed(double v, double top) { return -130 + 257 * std::clamp(v / top, 0., 1.02); }
double LexRevs(double v, double top) { return -143 + 161.6 * std::clamp(v / top, 0., 1.07); }
double LexSmall(double share) { return -152 + 124 * std::clamp(share, 0., 1.); } // from the foot, clockwise
void FaceLexus(Painter& p, Fonts& F, const Dials& s) {
    const Rgb dark{.13, .126, .126};
    const auto at = [](double x, double y, double a, double r) { return std::array{x + std::sin(a / kDeg) * r, y - std::cos(a / kDeg) * r}; };
    const auto line = [&](double x0, double y0, double x1, double y1, double w, Rgb c) { p.Spoke(x0, y0, std::atan2(x1 - x0, y0 - y1) * kDeg, 0, std::hypot(x1 - x0, y1 - y0), w, w, c); };
    for (const double x : {kLexRevX, 792.}) p.Ring(x, kLexRevY, 0, 196, dark), p.Ring(x, kLexRevY, 193, 196, Rgb{.29, .282, .275});
    const int thousands = int(s.rpmTop / 1000), quarters = thousands > 10 ? 2 : 4, every = thousands > 10 ? 2 : 1;
    p.Arc(kLexRevX, kLexRevY, 168, 181, LexRevs(s.redRpm - 50, s.rpmTop), LexRevs(s.rpmTop * 1.07, s.rpmTop), {.667, .11, .086});
    for (int i = 0; i <= thousands * quarters; i++) {
        const double v = double(i) / quarters; const bool big = i % quarters == 0, red = v * 1000 >= s.redRpm;
        if (big || v * 1000 < s.redRpm - 150) p.Spoke(kLexRevX, kLexRevY, LexRevs(v, thousands), big ? 164 : 170, 181, big ? 5 : 2.6, big ? 5 : 2.6, red ? Rgb{.275, .047, .04} : kLexInk);
        if (big && i / quarters % every == 0) p.Turned(F.din, kLexRevX, kLexRevY, LexRevs(v, thousands), 144, 19, std::to_string(i / quarters), kLexInk);
    }
    const std::string word = "x1000 r/min";
    for (size_t i = 0; i < word.size(); i++) p.Turned(F.sans, kLexRevX, kLexRevY, 197 - double(i) * 4.6, 170, 11.5, word.substr(i, 1), kLexInk, true);
    const auto lcd = [&](double x, double y, double w, double h) { p.Box(x - 3, y - 3, w + 6, h + 6, 5, Rgb{.07, .07, .07}), p.Box(x, y, w, h, 3, [=](double, double Y) { return Mul(kLexLcd, 1.03 - .1 * (Y - y) / h); }); };
    lcd(236, 366, 40, 48), lcd(782, 276, 182, 38);
    p.Text(F.sans, 942, 300, 8, s.metric ? "km" : "mi", kLexLcdInk);
    for (int i = 0; i <= 16; i++) { const bool b = i % 8 == 0; p.Spoke(kLexTankX, kLexTankY, -6 + 98 * i / 16., b ? 82 : 90, 102, b ? 6 : 2.4, b ? 6 : 2.4, kLexInk); }
    p.Text(F.din, 797, 128, 17, "F", kLexInk), p.Text(F.din, 930, 250, 17, "E", kLexInk);
    p.Box(748, 117, 15, 21, 2, kLexInk), p.Box(751, 120, 9, 7, 1, dark), line(764, 121, 769, 125, 2, kLexInk), line(769, 124.5, 769, 135, 2, kLexInk), line(769.8, 135, 764, 135, 2, kLexInk);
    // The big dial over both: a flat foot, the figures on its rim, a knurled ring, the silver disc.
    const auto big = [&](double r, double foot, auto colour) { p.Shape(kLexX - r, kLexY - r, kLexX + r, foot, [=](double x, double y) { return std::max(std::hypot(x - kLexX, y - kLexY) - r, y - foot); }, colour); };
    const auto one = [](Rgb c) { return [=](double, double) { return c; }; };
    big(258, 496, one({.07, .07, .07})), big(254, 494, one({.42, .41, .395}));
    big(252.5, 492.5, [](double x, double y) { const double v = (50 + 20 * std::clamp((258 - std::hypot(x - kLexX, y - kLexY)) / 70, 0., 1.)) / 255; return Rgb{v + .008, v, v - .008}; });
    p.Ring(kLexX, kLexY, 0, 197, Rgb{.094, .094, .094});
    for (int i = 0; i < 180; i++) { const double l = (118 + 70 * std::cos((i * 2 + 35) / kDeg)) / 255; p.Spoke(kLexX, kLexY, i * 2, 178, 193, 3.4, 3.4, {l, l, l - .012}); }
    p.Ring(kLexX, kLexY, 0, 176, Rgb{.275, .267, .26});
    p.Ring(kLexX, kLexY, 0, 173.5, [](double x, double y) { // brushed, with a grain
        uint32_t n = uint32_t(int(x)) * 374761393u + uint32_t(int(y)) * 668265263u; n = (n ^ (n >> 13)) * 1274126177u;
        const double v = (214 - 34 * std::hypot(x - kLexX, y - kLexY) / 174 + double((n >> 16) % 15) - 7) / 255; return Rgb{v, v - .012, v - .035};
    });
    const int step = s.speedTop > 260 ? 20 : 10;
    for (int v = 0, i = 0; v <= s.speedTop; v += step, i++) {
        const double a = LexSpeed(v, s.speedTop); const auto q = at(kLexX, kLexY, a, i % 2 ? 227 : 206);
        p.Ring(q[0], q[1], 0, i % 2 ? 3.6 : 2.4, kLexInk);
        if (i % 2 == 0) p.Turned(F.din, kLexX, kLexY, a, 228, 21, std::to_string(v), kLexInk);
    }
    p.Turned(F.din, kLexX, kLexY, 143, 232, 14, s.metric ? "km/h" : "mph", kLexInk, true);
    const char* labels[3][3] = {{s.unit > 1 ? "60" : "0", s.unit > 1 ? "30" : "10", s.unit > 1 ? "0" : "20"}, {"18V", "9", "0"}, {"H", "", "C"}};
    for (int i = 0; i < 3; i++) {
        const double x = kLexSmall[i][0], y = kLexSmall[i][1]; const int n = i ? 12 : 8, every4 = i == 0 ? 4 : i == 1 ? 6 : 12;
        p.Ring(x, y, 0, 68, Rgb{.47, .46, .44}), p.Ring(x, y, 0, 66, Rgb{.196, .188, .18});
        for (int k = 0; k <= n; k++) { const bool b = k % every4 == 0; p.Spoke(x, y, -28 - 124. * k / n, b ? 48 : 52, 60, b ? 3.6 : 1.8, b ? 3.6 : 1.8, i == 2 && k <= 1 ? Rgb{.886, .157, .11} : kLexInk); }
        p.Text(F.din, x - (i == 1 ? 0 : 5), y - 49, 10.5, labels[i][0], kLexInk), p.Text(F.din, x - 5, y + 49, 10.5, labels[i][2], kLexInk);
        if (labels[i][1][0]) p.Text(F.din, x - (i ? 34 : 31), y, 10.5, labels[i][1], kLexInk);
        p.Ring(x, y, 0, 12, Rgb{.086, .086, .086});
    }
    p.Text(F.din, 540, 149, 9.5, s.unit > 1 ? "mpg" : "l/100km", kLexInk);
    p.Box(634, 258, 28, 21, 3, kLexInk), p.Box(636.5, 260.5, 23, 16, 1.5, Rgb{.196, .188, .18}), p.Box(640, 255, 5, 4, 0, kLexInk), p.Box(651, 255, 5, 4, 0, kLexInk);
    p.Box(640, 268, 6, 1.6, 0, kLexInk), p.Box(650, 268, 6, 1.6, 0, kLexInk), p.Box(652.2, 265.8, 1.6, 6, 0, kLexInk);
    p.Box(540, 346, 4, 24, 1, kLexInk), p.Box(544, 349, 8, 3, 0, kLexInk), p.Box(544, 356, 8, 3, 0, kLexInk);
    for (int j = 0; j < 24; j++) line(530 + j, 374 + 2 * std::sin(j * .9), 531.1 + j, 374 + 2 * std::sin((j + 1) * .9), 2, kLexInk);
}

// ---- the moving parts in the atlas ----
struct Cell { int x, y, w, h; };
constexpr int kStrip = 13, kDigitH = 36;                                  // the drums: 9, 0 .. 9, 0, 1 above each other
constexpr Cell kDrum{0, 0, 28, kStrip * kDigitH}, kLastDrum{30, 0, 28, kStrip * kDigitH};
constexpr Cell kSpeedBand{64, 0, 280, 366}, kRevBand{346, 0, 274, 332}, kFuelBars{920, 0, 42, 142}, kTempBars{970, 0, 42, 142}; // 80s, lit
constexpr Cell GearCell(int i) { return {64 + i * 46, 0, 44, 60}; }       // 60s: 1-9, R, N
constexpr Cell SegCell(int i) { return {64 + i * 42, 370, 42, 78}; }      // 0-9, N, R, -
constexpr double kSegX = 10, kSegY = 10, kSegW = 23, kSegH = 58;          // of the figure in its cell
constexpr Cell kDot{64, 452, 32, 32}, kDisc{100, 452, 16, 16}, kCylinder{120, 452, 8, 36};
constexpr Cell kNeedle{918, 150, 28, 224}, kSmallNeedle{950, 150, 20, 100}, kHub{942, 270, 80, 80}, kSmallHub{950, 352, 40, 40};
constexpr double kPivot = 184, kSmallPivot = 80; // from the needles' tops to their hubs

double DrumR(double h) { return h * 1.3; }
struct DrumLook { Rgb drum, digit, last, lastDigit; };

void Store(const Painter& p, std::vector<uint32_t>& atlas, int width, int x, int y) { // straight alpha; light beyond the ink becomes a veil
    for (int j = 0; j < p.h; j++)
        for (int i = 0; i < p.w; i++) {
            const auto& c = p.px[size_t(j) * size_t(p.w) + size_t(i)];
            const float a = std::min(1.f, std::max({c[3], c[0], c[1], c[2]}));
            uint32_t out = uint32_t(std::lround(a * 255)) << 24;
            for (size_t q = 0; q < 3 && a > 0; q++) out |= uint32_t(std::lround(std::clamp(c[q] / a, 0.f, 1.f) * 255)) << (8 * q);
            atlas[size_t(y + j) * size_t(width) + size_t(x + i)] = out;
        }
}

struct Look { // of a style: where its moving parts stand
    std::array<double, 2> x; double y, r, sweep, tip; // the big dials
    double drumX, drumY, drumW, drumH;                // the odometer
};
constexpr Look kLooks[] = {{}, {{k60X[0], k60X[1]}, k60Y, k60R + 12, k60Sweep, k60R - 26, k60X[0], k60Y + 128, 21, 32}, {{k70X[0], k70X[1]}, k70Y, k70R, k70Sweep, 150, k70X[0], k70Y + 114, 21, 32}, {{}, 0, 0, 0, 0, 505, 430, 25, 40},
                           {{k36X[0], k36X[1]}, k36Y, k36R, k36Sweep, k36R - 18, k36X[0], k36Y, 0, 0}, {{kVagX[0], kVagX[1]}, kVagY, kVagR, kVagSweep, kVagR - 24, kVagX[0], kVagY + 118, 23, 35},
                           {{kAlfaX[0], kAlfaX[1]}, kAlfaY, kAlfaR, 0, kAlfaR - 20, 0, 0, 0, 0}, {{kLexX, kLexRevX}, kLexRevY, 196, 0, 182, 0, 0, 0, 0}};

void PaintParts(Style style, const Dials& s, const DrumLook* drums, Fonts& F, std::vector<uint32_t>& atlas, int width) {
    const auto store = [&](const Painter& p, const Cell& c) { Store(p, atlas, width, c.x, c.y); };
    const bool darkInk = style == kR34 || style == kMx5 || style == kMini || style == kImpreza || style == kImpreza2 || style == kGc8 || style == kGc8Sti || (style >= kBenzWood && style <= kSlkRed); // figures on a lit display
    if (style != k90s && (!OfModel(style) || drums)) {
        const DrumLook l = drums ? *drums : style == k60s ? DrumLook{{.03, .03, .03}, {.96, .94, .86}, {.93, .91, .83}, {.05, .05, .05}} : style == k70s ? DrumLook{{.04, .05, .045}, {.72, 1, .82}, {.86, .34, .06}, {.04, .02, 0}}
                         : style == k80s ? DrumLook{{.05, .05, .055}, {.9, .9, .88}, {.88, .88, .86}, {.06, .06, .06}} : DrumLook{{.035, .035, .035}, {.93, .95, .9}, {.92, .93, .9}, {.8, .06, .04}};
        Font& f = style == k60s ? F.geo : style == k90sVag || drums ? F.din : F.sans;
        const double cap = .6 * kDigitH / (DrumR(1) * 36 / kDeg);
        for (const bool last : {false, true}) {
            Painter p(kDrum.w, kDrum.h);
            p.Box(0, 0, kDrum.w, kDrum.h, 0, last ? l.last : l.drum);
            for (int i = 0; i < kStrip; i++) p.Text(f, kDrum.w / 2., (i + .5) * kDigitH, cap, std::to_string((i + 9) % 10), last ? l.lastDigit : l.digit);
            store(p, last ? kLastDrum : kDrum);
        }
        Painter shade(kCylinder.w, kCylinder.h);
        shade.Shape(0, 0, kCylinder.w, kCylinder.h, [](double, double) { return -1.; }, [](double, double) { return Rgb{0, 0, 0}; });
        for (int j = 0; j < kCylinder.h; j++) {
            const double y = (j + .5) / kCylinder.h - .5, lit = std::pow(std::cos(std::asin(y / DrumR(1))), 2.2) * (1.0 - .2 * (y + .5));
            for (int i = 0; i < kCylinder.w; i++) shade.px[size_t(j * kCylinder.w + i)] = {0, 0, 0, float(std::clamp(1 - lit, 0., 1.))};
        }
        store(shade, kCylinder);
    }
    { // the dot, and one for a decimal point
        Painter p(kDot.w, kDot.h);
        const Rgb red{1, .16, .05};
        for (int i = 4; i > 0; i--) p.Ring(16, 16, 0, 6.2 * (1 + i * .35), red, .1);
        p.Ring(16, 16, 0, 6.2, red), p.Ring(14.4, 14.4, 0, 2.5, Mix(red, {1, 1, 1}, .6), .8);
        store(p, kDot);
        Painter disc(kDisc.w, kDisc.h);
        disc.Ring(8, 8, 0, 7, Rgb{1, 1, 1});
        store(disc, kDisc);
    }
    if (style != k60s)
        for (int i = 0; i < 13; i++) {
            Painter p(SegCell(0).w, SegCell(0).h);
            if (OfModel(style) && style != kS2000 && style != kE36 && style != kE46 && style != kE39 && style != kE39Day && !(style >= kZ33 && style <= kZ33Cyan) && style != kAlfa156 && style != kAe86D && style != kZ31 && !(style >= kEvo4 && style <= kSupraWhite) && !(style >= kSlk && style <= kSlkRed) && style < kE30) p.Text(F.din, kSegX + kSegW / 2, kSegY + kSegH / 2, kSegH, std::string(1, "0123456789NR-"[i]), {1, 1, 1});
            else Seg7(p, kSegX, kSegY, kSegW, kSegH, "0123456789NR-"[i], {1, 1, 1}, 0);
            if (style != k90s && style != kLexus && !darkInk) p.Bloom(4, .5); // a display is lit from behind, the others shine themselves
            store(p, SegCell(i));
        }
    else
        for (int i = 0; i < 11; i++) {
            Painter p(GearCell(0).w, GearCell(0).h);
            p.Text(F.geo, GearCell(0).w / 2., GearCell(0).h / 2., 46, std::string(1, "123456789RN"[i]), {1, 1, 1});
            store(p, GearCell(i));
        }
    if (style == k80s) {
        Painter lit(kW, kH);
        Band80(lit, s, 1);
        lit.Bloom(6, .4);
        const auto part = [&](const Cell& c, double x, double y) {
            Painter p(c.w, c.h);
            p.Put(lit, -int(x), -int(y));
            store(p, c);
        };
        part(kSpeedBand, kSpeedAt[0], kSpeedAt[1]), part(kRevBand, kRevAt[0], kRevAt[1]);
        Painter fuel(kFuelBars.w, kFuelBars.h), temp(kTempBars.w, kTempBars.h);
        for (int i = 0; i < kBars; i++) fuel.Box(0, 129 - i * 16, 42, 12, 1, i < 2 ? kHot : i < 3 ? kAmber : kLime), temp.Box(0, 129 - i * 16, 42, 12, 1, i > 7 ? kHot : i > 6 ? kAmber : kTeal);
        store(fuel, kFuelBars), store(temp, kTempBars);
        return;
    }
    if (style >= kPorsche) return; // model_gauges.inc paints its own
    // Needles point up, their shadow falls to the right below.
    const double tip = kLooks[style].tip, small = style == k60s ? 62 : style == k70s ? 74 : style == k90s ? 54 : OfModel(style) ? 50 : 60;
    const auto needle = [&](const Cell& c, double pivot, double r, double w, bool big) {
        Painter p(c.w, c.h);
        const double x = c.w / 2.;
        const auto spoke = [&](double from, double to, double w0, double w1, Rgb colour, double alpha = 1, double dx = 0) { p.Spoke(x + dx, pivot, 0, from, to, w0, w1, colour, alpha); };
        if (style == k60s) spoke(big ? -r * .2 : 0, r - 2, w * 1.5, w * .6, {0, 0, 0}, .3, 3), spoke(big ? -r * .22 : 0, r, w * 1.5, w * .45, {.97, .96, .92});
        else if (style == k70s) spoke(0, r - 2, w, w * .7, {0, 0, 0}, .3, 3), spoke(0, r, w, w * .62, kTube), spoke(0, r, w * .25, w * .2, {1, .74, .35});
        else if (style == kLexus && big) spoke(0, r - 2, w, w, {0, 0, 0}, .4, 3), spoke(0, r, w, w, kLexNeedle), spoke(24, r - 4, w * .28, w * .28, {1, .59, .49}), spoke(-9, 21, w * 1.15, w * 1.15, {.933, .933, .925});
        else if (style == kLexus) spoke(-18, r - 1, w, w, {0, 0, 0}, .4, 2), spoke(-18, r, w, w, kLexInk);
        else if (style == kAlfa) spoke(0, r - 2, w, w * .6, {0, 0, 0}, .45, 3), spoke(0, r, w, w * .85, {1, .26, .14}), spoke(0, r - 3, w * .3, w * .3, {1, .69, .59});
        else spoke(0, r - 2, w, w * .6, {0, 0, 0}, .3, 3), spoke(0, r, w, w * .5, style == k90s ? kSignal : kRedNeedle);
        store(p, c);
    };
    needle(kNeedle, kPivot, tip, style == kLexus ? 6.4 : style == kAlfa ? 5 : style == k60s ? 6 : style == k90s ? 9 : 10, true), needle(kSmallNeedle, kSmallPivot, small, style == kAlfa ? 3.6 : style == k60s ? 5 : 7, false);
    const auto hub = [&](const Cell& c, double r) {
        Painter p(c.w, c.h);
        const double x = c.w / 2.;
        if (style == k60s) Hub(p, x, x, r, {.18, .18, .2}, {.95, .96, 1}), Hub(p, x, x, r * .45, {.45, .45, .48}, {1, 1, 1});
        else if (style == kLexus) p.Ring(x, x, 0, r, Rgb{.2, .21, .225}), p.Ring(x, x, 0, r - 1.8, Rgb{.066, .07, .078});
        else if (style == kAlfa) p.Ring(x, x, 0, r, [&](double X, double Y) { const double v = .26 - .13 * std::hypot(X - x, Y - x) / r; return Rgb{v, v, v}; });
        else Hub(p, x, x, r, {.02, .02, .02}, {.21, .22, .22});
        store(p, c);
    };
    hub(kHub, style == kLexus ? 21 : style == kAlfa ? 22 : style == k60s ? 20 : style == k70s ? 30 : style == k90s ? 29 : 33), hub(kSmallHub, style == kAlfa ? 15 : style == k60s ? 12 : 14);
}

using Tint = std::array<uint8_t, 3>;
Tint Of(Rgb c) { return {uint8_t(std::lround(c.r * 255)), uint8_t(std::lround(c.g * 255)), uint8_t(std::lround(c.b * 255))}; }

struct Parts { // places the pieces: cluster units in, the HUD's layout out
    std::vector<GaugeQuad>& quads; int style;
    double X(double x) const { return period::X(x, style); }
    double Y(double y) const { return period::Y(y, style); }
    void Put(double x, double y, double w, double h, double u, double v, double uw, double vh, Tint c = {255, 255, 255}) {
        GaugeQuad q;
        const float x0 = float(X(x)), x1 = float(X(x + w)), y0 = float(Y(y)), y1 = float(Y(y + h)), u0 = float(u), u1 = float(u + uw), v0 = float(v), v1 = float(v + vh);
        q.x = {x0, x1, x1, x0}, q.y = {y0, y0, y1, y1}, q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1}, q.color = c;
        quads.push_back(q);
    }
    void Put(double x, double y, double w, double h, const Cell& c, Tint tint = {255, 255, 255}) { Put(x, y, w, h, c.x, c.y, c.w, c.h, tint); }
    void Needle(double x, double y, double angle, bool big, bool hubToo = true) {
        const Cell& c = big ? kNeedle : kSmallNeedle;
        const double s = std::sin(angle / kDeg), k = std::cos(angle / kDeg), up = big ? kPivot : kSmallPivot, down = c.h - up, h = c.w / 2.;
        GaugeQuad q;
        const double cx[] = {-h, h, h, -h}, cy[] = {-up, -up, down, down};
        for (size_t i = 0; i < 4; i++) q.x[i] = float(X(x + cx[i] * k - cy[i] * s)), q.y[i] = float(Y(y + cx[i] * s + cy[i] * k));
        const float u0 = float(c.x), u1 = float(c.x + c.w), v0 = float(c.y), v1 = float(c.y + c.h);
        q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1};
        quads.push_back(q);
        if (!hubToo) return;
        const Cell& hub = big ? kHub : kSmallHub;
        Put(x - hub.w / 2., y - hub.h / 2., hub.w, hub.h, hub);
    }
    // The needle on its hub, of another length: r from the hub to the tip, `wide` and `hub` = parts of the painted ones.
    void Over(double x, double y, double angle, double r, double wide, double hub) {
        Put(x - kHub.w * hub / 2, y - kHub.h * hub / 2, kHub.w * hub, kHub.h * hub, kHub);
        const double s = std::sin(angle / kDeg), k = std::cos(angle / kDeg), long_ = r / 182;
        GaugeQuad q;
        const double cx[] = {-1, 1, 1, -1}, cy[] = {-kPivot, -kPivot, kNeedle.h - kPivot, kNeedle.h - kPivot};
        for (size_t i = 0; i < 4; i++) { const double a = cx[i] * wide * kNeedle.w / 2., b = cy[i] * long_; q.x[i] = float(X(x + a * k - b * s)), q.y[i] = float(Y(y + a * s + b * k)); }
        const float u0 = float(kNeedle.x), u1 = float(kNeedle.x + kNeedle.w), v0 = float(kNeedle.y), v1 = float(kNeedle.y + kNeedle.h);
        q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1};
        quads.push_back(q);
    }
    void Turned(double x, double y, double angle, const Cell& c, double pivotX, double pivotY) {
        const double s = std::sin(angle / kDeg), k = std::cos(angle / kDeg);
        GaugeQuad q;
        const double cx[] = {-pivotX, c.w - pivotX, c.w - pivotX, -pivotX}, cy[] = {-pivotY, -pivotY, c.h - pivotY, c.h - pivotY};
        for (size_t i = 0; i < 4; i++) q.x[i] = float(X(x + cx[i] * k - cy[i] * s)), q.y[i] = float(Y(y + cx[i] * s + cy[i] * k));
        const float u0 = float(c.x), u1 = float(c.x + c.w), v0 = float(c.y), v1 = float(c.y + c.h);
        q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1};
        quads.push_back(q);
    }
    // In letters of `size`, as the painted ones; `side` -1 = ends at x, 0 = centred, 1 = begins there.
    void Written(double x, double y, double size, const std::string& s, Tint tint, int side = 0, double pitch = 1.42) {
        const double h = size * .7, w = h * .396; double wide = 0;
        for (const char c : s) wide += w * (c == '.' ? .5 : pitch);
        Digits(side < 0 ? x : side > 0 ? x + wide : x + wide / 2, y - h / 2, w, h, s, tint, pitch);
    }
    void Digit(double x, double y, double w, double h, char c, Tint tint) { // the figure's top left corner
        const size_t at = std::string_view("0123456789NR-").find(c);
        if (at == std::string_view::npos) return;
        const Cell cell = SegCell(int(at));
        const double sx = w / kSegW, sy = h / kSegH;
        Put(x - kSegX * sx, y - kSegY * sy, cell.w * sx, cell.h * sy, cell, tint);
    }
    void Digits(double right, double y, double w, double h, const std::string& s, Tint tint, double pitch = 1.28) {
        double x = right;
        for (size_t i = s.size(); i-- > 0;) {
            const double gap = style == kS2000 ? .16 : OfModel(style) ? .5 : .16; // its figures are a font's, as wide as their pitch
            if (s[i] == '.') { Put(OfModel(style) ? x - w * .2 - h * .07 : x - w * .02 - h * .07, y + h * .87, h * .14, h * .14, kDisc, tint), x -= w * gap; continue; }
            x -= w * pitch, Digit(x + w * (pitch - 1) * .6, y, w, h, s[i], tint);
        }
    }
    // A drum moves only while the one to its right passes from 9 to 0. Turned back by hand they no longer line up.
    void Drums(const Look& l, double clock, bool tampered) {
        constexpr double kLean[7] = {0, .03, -.17, .2, -.11, .24, -.06};
        constexpr int kPieces = 4; // of the cylinder's height, each flat
        const double tenths = std::fmod(clock * 10, 1e7), x0 = l.drumX - 3.5 * l.drumW, R = DrumR(l.drumH);
        double before = 0;
        for (int i = 0; i < 7; i++) {
            const double at = i ? std::fmod(std::floor(tenths / std::pow(10, i) + 1e-9), 10) + std::max(0., before - 9) : std::fmod(tenths, 10);
            before = at;
            const double shown = std::fmod(at + (tampered ? kLean[i] : 0) + 10, 10), x = x0 + (6 - i) * l.drumW;
            const Cell& c = i ? kDrum : kLastDrum;
            const auto v = [&](double part) { return c.y + (shown + 1.5 + std::asin((part - .5) * l.drumH / R) * kDeg / 36) * kDigitH; };
            for (int k = 0; k < kPieces; k++) {
                const double a = double(k) / kPieces, b = double(k + 1) / kPieces;
                Put(x + .8, l.drumY + (a - .5) * l.drumH, l.drumW - 1.6, l.drumH / kPieces, c.x + 1, v(a), c.w - 2, v(b) - v(a));
            }
        }
        Put(x0, l.drumY - l.drumH / 2, 7 * l.drumW, l.drumH, kCylinder);
    }
};

#include "gt2view/gauge_feet.inc"
static_assert(std::size(kFeet) == kStyles);
int FootOf(int style) { return std::min(500, kFeet[style].edge - kFeet[style].cut); } // none lower than the design's foot
#include "gt2view/model_gauges.inc"
} // namespace

double Y(double y, int style) { return kBottom - (FootOf(style) - y) * Scale(style); }

int Year(int year) { return year <= 0 || year >= 100 ? year : year + (year < 30 ? 2000 : 1900); }

Style StyleOf(int year, bool vag) {
    return year <= 0 || year >= 2000 ? kNone : year < 1970 ? k60s : year < 1980 ? k70s : year < 1990 ? k80s : vag ? k90sVag : k90s;
}

Round Tach(const GaugeFace& f) {
    if (f.period <= kNone || f.period >= kStyles || f.period == k80s) return {};
    if (f.period == kP106D || f.period == kBenzOld) return {}; // they have a clock there
    if (C4(f.period)) return {X(288, f.period), Y(312, f.period), 112 * Scale(f.period)}; // inside its wing
    if (f.period == kPre4) return {X(258, f.period), Y(264, f.period), 126 * Scale(f.period)}; // inside its flat display, the fan is wider than that
    if (f.period >= kPorsche) { const Model& m = ModelOf(f.period); return {X(m.revs.x, f.period), Y(m.revs.y, f.period), m.revs.r * Scale(f.period)}; }
    const Look& l = kLooks[f.period];
    return {X(l.x[1], f.period), Y(l.y, f.period), l.r * Scale(f.period)};
}

Place Plates(const GaugeFace& f) {
    const int s = f.period;
    const auto at = [&](double left, double right, double y) { return Place{X(left, s), X(right, s), Y(y, s) - 10, Y(y, s) - 10}; };
    const double column = f.automatic && !SelectorOf(s) ? 52 : 0; // the gear letters stand at the end
    if (s == kAlfa) return at(140, 860 - column, 106);
    if (s == kLexus) return at(172, 846, 92);
    if (!OfModel(s)) { const double y = 129 + (500 - FootOf(s)) * Scale(s); return {X(212, s), X(788 - column * 1.6, s), y, y}; }
    const Model& m = ModelOf(s); Place p = at(230, 814 - column, m.top);
    if (m.trip.r > 0 && f.economyUnit) p.right = X(520 - column, s); // left of the computer
    return p;
}

int SpeedTop(int style, bool metric, double top) {
    const bool drawn = style >= kPorsche;
    const int least = drawn ? int(metric ? ModelOf(style).speed.top : ModelOf(style).speed.mph) : OfModel(style) ? metric ? 240 : 160 : metric ? 120 : 80, step = !drawn && top > 260 ? 40 : 20;
    return top <= least ? least : std::min(int(std::ceil(top / step)) * step, metric ? 400 : 260);
}

void Paint(const GaugeFace& f, std::vector<uint32_t>& atlas, int width) {
    constexpr double kSolid = .74; // the road shows through the faces
    const Dials s{double(f.speedTop), f.thousands * 1000., double(f.redRpm), f.metric, std::clamp(f.economyUnit, 0, 3)};
    Fonts F;
    Painter p(kW, kH);
    const auto window = [&](Rgb frame) { // the odometer's
        const Look& l = kLooks[f.period];
        p.Box(l.drumX - 3.5 * l.drumW - 7, l.drumY - l.drumH / 2 - 7, 7 * l.drumW + 14, l.drumH + 14, 6, frame);
        p.Box(l.drumX - 3.5 * l.drumW - 4, l.drumY - l.drumH / 2 - 4, 7 * l.drumW + 8, l.drumH + 8, 4, Rgb{.01, .01, .01});
    };
    const auto panel = [&](double x, double y, double w, double h, Rgb lamp) { // a display lit from behind
        p.Box(x - 4, y - 4, w + 8, h + 8, 6, Rgb{.07, .07, .075});
        p.Box(x, y, w, h, 3, [&](double at, double down) { return Mul(lamp, 1.02 - .45 * std::abs(at - x - w / 2) / w - .12 * (down - y) / h); });
    };
    const auto ghost = [&](double right, double y, double w, double h, int n, Rgb c, double pitch = 1.28) {
        for (int i = 1; i <= n; i++) Seg7(p, right - w * pitch * i + w * (pitch - 1) * .6, y, w, h, '8', Mul(c, .07), 0);
    };
    switch (f.period) {
    case k60s:
        Face60(p, F, s, kSolid), window({.42, .42, .42});
        for (const double x : k60X) Glass(p, x, k60Y, k60R - 7, .07);
        Glass(p, 500, 402, 80, .09), Glass(p, 500, 98, 49, .09);
        break;
    case k70s:
        Face70(p, F, s, kSolid), window({.10, .11, .105});
        p.Box(k70X[1] - 27, k70Y + 60, 54, 62, 7, Rgb{.11, .015, .01});
        for (const double x : k70X) Glass(p, x, k70Y, k70R * .84, .035);
        break;
    case k80s:
        Face80(p, F, s, kSolid), window({.2, .2, .21});
        ghost(352, 318, 45, 88, 3, kAmber), ghost(938, 330, 40, 74, 2, kAmber), ghost(460, 262, 44, 80, 1, kLime);
        for (int i = 0; i < kBars; i++) p.Box(442, 193 - i * 16, 42, 12, 1, Mul(i < 2 ? kHot : i < 3 ? kAmber : kLime, .15)), p.Box(565, 193 - i * 16, 42, 12, 1, Mul(i > 7 ? kHot : i > 6 ? kAmber : kTeal, .15));
        break;
    case k90s: Face36(p, F, s, kSolid), panel(k36X[0] - 74, k36Y + 76, 148, 38, {1, .56, .12}), panel(474, 366, 52, 66, {1, .56, .12}); break;
    case kAlfa: FaceAlfa(p, F, s, f.surround * .5); break;
    case kLexus: FaceLexus(p, F, s); break;
    case k90sVag:
        FaceVag(p, F, s, kSolid), window({.10, .10, .105});
        p.Box(426, 334, 148, 108, 8, Rgb{.13, .018, .012});
        if (s.unit) p.Text(F.din, 531, 418, 12, kUnitNames[s.unit], {1, .30, .10});
        break;
    default: FaceModel(p, F, f); break;
    }
    if (const Selector* l = f.automatic && f.period == kLexus ? SelectorOf(kLexus) : nullptr) for (size_t i = 0; i < l->letters.size(); i++) Write(p, F, l->face, l->At(i)[0], l->At(i)[1], l->size, std::string(1, l->letters[i]), l->ink);
    Store(p, atlas, width, 0, kRow);
    const bool drawn = f.period >= kPorsche;
    PaintParts(Style(f.period), s, drawn && ModelOf(f.period).odo.kind == kDrums ? &ModelOf(f.period).odo.drum : nullptr, F, atlas, width);
    if (drawn) PaintHands(f.period, f, F, atlas, width);
    if (f.automatic) PaintSelector(f.period, F, atlas, width);
}

bool HasSelector(int style) { return style > kNone && style < kStyles; }

namespace {
// The selector's letters are painted on the face; the engaged ones are put over them in the lamp's colour.
void Selected(Parts& b, int style, char gear, Tint c) {
    const Selector& s = *SelectorOf(style);
    for (size_t i = 0; i < s.letters.size(); i++) {
        const char l = s.letters[i];
        if (l != gear && !(l == 'D' && gear >= '1' && gear <= '9')) continue;
        const auto at = s.At(i); b.Put(at[0] - s.w / 2, at[1] - s.h / 2, s.w, s.h, LetterCell(i), c);
    }
}
// A cluster without a place for it: a narrow capsule above, beside the computer. The letters, and under them the gear it has chosen.
void Column(Parts& b, const GaugeFace& f, const GaugeState& s, char gear) {
    const int style = f.period; const bool model = style >= kPorsche;
    const Rgb lamp = style == k60s ? kCream : style == k70s ? kMint : style == k80s ? kTeal : style == k90s ? kLcd : style == k90sVag ? kGreen : style == kAlfa ? kAlfaLit : !model ? C(255, 150, 110) : ModelOf(style).trip.r > 0 ? ModelOf(style).trip : style == kGolf2 ? ModelOf(style).hand.c : ModelOf(style).gear.c;
    const bool beside = model && ModelOf(style).trip.r > 0 && f.economyUnit;
    const double z = model || style == kAlfa ? 1 : 1.4, w = 42 * z, h = 139 * z, x = beside ? kTripX - w - 8 : 976 - w, y = (model ? ModelOf(style).top : style == kLexus ? 92 : style == kAlfa ? 106 : 40) - 8 - h, mid = x + w / 2;
    const auto capsule = [&](double in, Tint c) {
        const double r = w / 2 - in, top = y + in, foot = y + h - in;
        b.Put(mid - r, top, 2 * r, r, kDisc.x, kDisc.y, kDisc.w, kDisc.h / 2., c), b.Put(mid - r, top + r, 2 * r, foot - top - 2 * r, Cell{105, 457, 6, 6}, c), b.Put(mid - r, foot - r, 2 * r, r, kDisc.x, kDisc.y + kDisc.h / 2., kDisc.w, kDisc.h / 2., c);
    };
    capsule(0, {10, 10, 11}), capsule(1.6, {78, 82, 86}), capsule(3.4, {24, 26, 28});
    const bool drive = gear >= '1' && gear <= '9';
    const Tint lit = s.slip ? Tint{255, 60, 48} : Of(s.clutch ? lamp : Mul(lamp, .45));
    for (size_t i = 0; i < kColumn.letters.size(); i++) {
        const char l = kColumn.letters[i]; const bool on = l == gear || (l == 'D' && drive);
        b.Put(mid - 12 * z, y + (12 + 22.5 * double(i)) * z, 24 * z, 24 * z, LetterCell(i), on ? lit : Tint{112, 114, 112});
    }
    if (drive) b.Digit(mid - 5 * z, y + 107 * z, 10 * z, 17 * z, gear, lit);
}
bool Stuttgart(int style) { return style >= kBenz && style <= kEKlSport; }
void BuildStuttgart(Parts& b, const GaugeFace& f, const GaugeState& s, const Model& m, double fuel, char gear) {
    const int style = f.period; const Tint lcd = Of(m.odo.c), hand = Of(m.hand.c); const auto& use = s.consumption;
    const double per = use.average > 0 ? use.average : use.now; const bool counts = f.economyUnit != 0;
    const std::string range = s.litres >= 0 && per > 0 ? std::to_string(std::clamp(int(s.litres / per * 100 * (f.metric ? 1 : kMilesPerKm)), 0, 9999)) : "--", heat = std::to_string(gt2::DisplayHeat(s.coolant ? std::clamp(s.coolant, 0, 199) : 90));
    const auto stick = [&](double x, double y, double a, double r0, double r1, double w0, double w1, Tint c) {
        const double si = std::sin(a / kDeg), co = -std::cos(a / kDeg), at[4][2] = {{r1, -w1 / 2}, {r1, w1 / 2}, {r0, w0 / 2}, {r0, -w0 / 2}}; GaugeQuad q;
        for (size_t i = 0; i < 4; i++) q.x[i] = float(b.X(x + si * at[i][0] - co * at[i][1])), q.y[i] = float(b.Y(y + co * at[i][0] + si * at[i][1])), q.u[i] = float(kDisc.x + 8), q.v[i] = float(kDisc.y + 8);
        q.color = c, b.quads.push_back(q);
    };
    const auto clock = [&](double right, double y, double h, Tint c) { // figures
        char time[8]; std::snprintf(time, sizeof time, "%02d%02d", int(s.hours) % 24, int(s.hours * 60) % 60);
        const bool thin = Slk(style); const double w = h * (thin ? .5 : .36), pitch = thin ? 1.42 : 2, mid = right - 2 * w * pitch; b.Digits(right, y, w, h, std::string(time).substr(2), c, pitch), b.Digits(mid - h * .18, y, w, h, std::string(time).substr(0, 2), c, pitch);
        for (const double at : {.25, .65}) b.Put(mid - h * .13, y + h * at, h * .14, h * .14, kDisc, c);
    };
    const double hour = std::fmod(s.hours, 12) * 30, minute = std::fmod(s.hours, 1) * 360;
    if (style < kBenzWood) stick(786, 312, hour, 0, 20, 5, 3, hand), stick(786, 312, minute, 0, 31, 4, 2.4, hand), b.Put(779, 305, 14, 14, kDisc, Of(kDarkHub));
    if (style == kBenzWood) {
        const Tint ink = Of(C(26, 30, 24));
        if (counts) b.Written(820, 265, 42, ConsumptionText(per, f.economyUnit), ink, -1); else clock(824, 253, 25, ink);
        clock(526, 354, 18, ink);
    }
    if (Slk(style)) {
        b.Written(207, 357.5, 23, heat, lcd, -1), b.Put(209, 349.5, 6, 6, kDisc, lcd), b.Put(210.6, 351.1, 2.8, 2.8, kDisc, style == kSlkRed ? Tint{250, 166, 40} : Tint{214, 74, 56}), clock(850, 350, 15.5, lcd);
        if (!f.automatic && counts) b.Written(539, 299, 22, range, lcd, -1);
    }
    const auto degree = [&](double x, double y, Tint back) { b.Put(x, y, 6, 6, kDisc, lcd), b.Put(x + 1.6, y + 1.6, 2.8, 2.8, kDisc, back); };
    const int trouble = TroubleOf(s);
    const auto message = [&](double x, double y, double z, Tint c) { b.Put(x, y, 130 * z, 64 * z, Cell{kWords.x + trouble % 4 * 130, kWords.y + trouble / 4 * 64, 130, 64}, c); };
    const auto sign = [&](double x, double y, double z, Tint c) { b.Put(x, y, 64 * z, 64 * z, Cell{kWords.x + 520, kWords.y, 64, 64}, c); };
    if (Clk(style)) {
        const Tint back = style == kClk ? Tint{54, 31, 16} : style == kClkBlue ? Tint{28, 24, 208} : Tint{49, 53, 44};
        b.Written(215, 371.5, 26, heat, lcd, -1), degree(217, 362, back), clock(845, 363, 17, lcd);
        if (trouble >= 0) { b.Put(417, 294, 166, 68, Cell{105, 457, 6, 6}, back), sign(417, 302, .84, style == kClk ? Tint{255, 120, 40} : Tint{255, 210, 60}), message(468, 297, .9, lcd); return; }
        if (!counts) return;
        b.Written(500, 311, 31, ConsumptionText(per, f.economyUnit), lcd, -1), b.Written(500, 343, 31, range, lcd, -1);
    }
    if (EKl(style)) {
        const Tint c{214, 228, 250}, white{255, 255, 255};
        for (int i = 0; i < 16; i++) { // the two columns
            const double y = 369 - i * 7.1, litres = (368 - y - 3) / 102, degrees = 40 + (358 - y - 3) / 1.025;
            if (fuel > litres) b.Put(85, y, 14, 5.4, Cell{105, 457, 6, 6}, s.fuelLow ? Tint{255, 140, 30} : Tint{240, 232, 190});
            if ((s.coolant ? s.coolant : 90) > degrees) b.Put(901, y, 14, 5.4, Cell{105, 457, 6, 6}, s.coolant >= kCoolantHot ? Tint{255, 50, 40} : Tint{232, 238, 244});
        }
        stick(236, 304, hour, -10, 62, 6.5, 4, hand), stick(236, 304, minute, -10, 88, 5, 3, hand), b.Put(227, 295, 18, 18, kDisc, Of(C(52, 54, 60)));
        if (trouble >= 0) { b.Put(405, 157, 190, 190, kRedDisc), sign(474, 170, .8, {255, 200, 60}), message(435, 230, 1, white); return; }
        if (!counts) { clock(530, 236, 30, c); return; }
        b.Written(512, 226, 34, ConsumptionText(per, f.economyUnit), c, -1), b.Written(512, 262, 34, range, c, -1);
    }
    (void)gear;
}
// The displays of the later ones: the odometer, how far the tank goes, what it drinks, and instead of that what is wrong.
void BuildMunich(Parts& b, const GaugeFace& f, const GaugeState& s, const Model& m) {
    const int style = f.period; const Tint lcd = Of(m.odo.c), warn{255, 176, 44}; const auto& use = s.consumption; const bool five = E34(style);
    if (!five && !E38(style)) return;
    const double per = use.average > 0 ? use.average : use.now, mid = five ? 504 : 488; const bool counts = f.economyUnit != 0;
    const std::string range = s.litres >= 0 && per > 0 ? std::to_string(std::clamp(int(s.litres / per * 100 * (f.metric ? 1 : kMilesPerKm)), 0, 9999)) : "--";
    const auto clock = [&](double x, double y, double h) { // centred
        char time[8]; std::snprintf(time, sizeof time, "%02d%02d", int(s.hours) % 24, int(s.hours * 60) % 60); const double w = h * .5;
        b.Digits(x + 2 * w * 1.42 + h * .15, y, w, h, std::string(time).substr(2), lcd, 1.42), b.Digits(x - h * .15, y, w, h, std::string(time).substr(0, 2), lcd, 1.42);
        for (const double at : {.24, .64}) b.Put(x - h * .03, y + h * at, h * .13, h * .13, kDisc, lcd);
    };
    const std::string heat = std::to_string(gt2::DisplayHeat(s.coolant ? std::clamp(s.coolant, 0, 199) : 90)); const double hx = five ? 352 : 640, hy = five ? 437 : 410.5;
    if (!five) { b.Written(hx, hy, 24, heat, lcd, -1), b.Put(hx + 1.5, hy - 9, 5.5, 5.5, kDisc, lcd), b.Put(hx + 3, hy - 7.5, 2.5, 2.5, kDisc, {10, 8, 8}); if (counts) b.Written(546, hy, 24, range, lcd, -1); }
    else if (counts) b.Written(hx, hy, 23, range, lcd, -1); else b.Written(hx - 6, hy, 23, heat, lcd, -1);
    const int trouble = TroubleOf(s);
    if (trouble >= 0) { // on a lit bar
        const double w = five ? 264 : 336, h = five ? 30 : 26, y = five ? 408 : 421; b.Put(mid - w / 2, y, w, h, Cell{105, 457, 6, 6}, {96, 20, 12});
        b.Put(mid - 131, y + h / 2 - 14.4, 262, 28.8, Cell{kWords.x + trouble % 2 * 292, kWords.y + trouble / 2 * 32, 292, 32}, warn); return;
    }
    const double y = five ? 423 : 435;
    if (counts) b.Written(mid - 4, y, 29, ConsumptionText(per, f.economyUnit), lcd, -1); else clock(mid, y - 10, 20);
    if (counts && five) { clock(594, y - 8, 15); }
}
void BuildModel(Parts& b, const GaugeFace& f, const GaugeState& s, double fuel, double heat, double clock, char gear) {
    const Model& m = ModelOf(f.period);
    const double top = RevTop(m, f.thousands), revs = std::max(0, s.rpm) / 1000.;
    char figures[16];
    std::snprintf(figures, sizeof figures, "%06d", int(clock) % 1000000);
    const auto lamp = [&](Rgb c) { // the gear: red when the clutch slips, dim while it is open; on a lit display the figure is dark
        const bool dark = c.r + c.g + c.b < .8;
        if (s.slip && Golf(f.period)) return Tint{255, 224, 0}; // red would not show
        return s.slip ? Tint{uint8_t(dark ? 200 : 255), uint8_t(dark ? 0 : 60), uint8_t(dark ? 0 : 48)} : s.clutch ? Of(c) : dark ? Of(Mix(c, {.6, .65, .55}, .55)) : Of(Mul(c, .45));
    };
    if (f.period == kS2000) {
        const double st = 2 * kBandEnd / kBandParts, end = -kBandEnd + std::round((BandTurn(revs, top) + kBandEnd) / st) * st, piece = st * 5;
        if (s.rpm > 100) for (double a = -kBandEnd; a < end - 1e-6; a += piece) { // the lit part, in straight pieces
            const double z = std::min(end, a + piece); GaugeQuad q;
            const double corners[4][2] = {{a, kBandR + 3}, {z, kBandR + 3}, {z, kBandR - 53}, {a, kBandR - 53}};
            for (size_t i = 0; i < 4; i++) {
                const double x = kBandX + std::sin(corners[i][0] / kDeg) * corners[i][1], y = kBandY - std::cos(corners[i][0] / kDeg) * corners[i][1];
                q.x[i] = float(b.X(x)), q.y[i] = float(b.Y(y)), q.u[i] = float(kBand.x + x - kBandAt[0]), q.v[i] = float(kBand.y + y - kBandAt[1]);
            }
            b.quads.push_back(q);
        }
        const std::string speed = std::to_string(std::clamp(s.speed, 0, 999));
        b.Digits(kBoxX + kBoxW - 20, kBoxY + 11, 50, 81, speed, {255, 246, 238}, 1.38);
        for (int i = 0; i < 6; i++) b.Digit(kBoxX + 10 + i * 21, kFootY + 19, 15, 25, figures[i], Of(m.odo.c));
        if (s.tampered) b.Put(kBoxX + 138, kFootY + 34, 9, 9, kDisc, Of(m.odo.c));
        b.Digit(kBoxX + kBoxW - 49, kFootY + 18, 19, 28, gear, s.slip ? Tint{140, 0, 0} : s.clutch ? Tint{255, 250, 235} : Tint{170, 74, 10});
        for (const auto& [x, y, share] : {std::tuple{66., 293.2, heat}, std::tuple{782.7, 293.2, fuel}}) b.Put(x + 2, y + 2, 147 * share, 13, Cell{105, 457, 6, 6}, {255, 150, 24});
    } else if (f.period == kAe86D) {
        const auto lamp1 = [&](double x, double y, double w, double h, Tint c) { b.Put(x, y, w, h, Cell{105, 457, 6, 6}, c); };
        const double red = f.redRpm / 1000.; const int lit = s.rpm > 100 ? std::max(1, int(std::ceil(std::min(revs / top, 1.) * kAeParts - .5))) : 0;
        for (int i = 0; i < lit; i++) { // little blocks along the curve
            const Along a = AeCurve((i + .5) / kAeParts); GaugeQuad q; const double cx[] = {-1, 1, 1, -1}, cy[] = {-1, -1, 1, 1};
            for (size_t k = 0; k < 4; k++) q.x[k] = float(b.X(a.x + cx[k] * a.dx * 4.3 - cy[k] * a.dy * 4)), q.y[k] = float(b.Y(a.y + cx[k] * a.dy * 4.3 + cy[k] * a.dx * 4)), q.u[k] = cx[k] < 0 ? 105.f : 111.f, q.v[k] = cy[k] < 0 ? 457.f : 463.f;
            q.color = (i + .5) / kAeParts * top >= red ? Tint{255, 44, 30} : i % 7 == 0 ? Tint{255, 90, 44} : Tint{250, 170, 40}; b.quads.push_back(q);
        }
        const std::string speed = std::to_string(std::clamp(s.speed, 0, 999)); const Tint green = Of(kAeGreen);
        for (size_t i = 0; i < speed.size(); i++) b.Digit(556 + 42. * double(3 - speed.size() + i), kAeY + 176, 31, 54, speed[i], green);
        const int full = int(std::lround(fuel * 17)), warm = std::clamp(int(std::lround(heat * 16)), 0, 16);
        for (int i = 0; i < full; i++) lamp1(76, kAeY + 135.5 + (16 - i) * 6.1, 26, 4.6, full <= 2 ? Tint{255, 90, 44} : green);
        lamp1(916, kAeY + 135.5 + (16 - warm) * 6.1, 26, 4.6, green);
        b.Digit(537, kAeY + 335.5, 15, 23, gear, s.slip ? Tint{255, 60, 48} : s.clutch ? green : Of(Mul(kAeGreen, .45)));
        Look l{}; l.drumX = m.odo.x, l.drumY = m.odo.y, l.drumW = m.odo.size * 6 / 7, l.drumH = m.odo.size * 1.32;
        b.Drums(l, clock, s.tampered);
        if (s.tampered) b.Put(m.odo.x + m.odo.size * 3, m.odo.y - 13, 26, 26, kDot);
    } else if (f.period == kC4Digital) {
        const auto piece = [&](const C4Piece& at, Tint c) {
            GaugeQuad q; const double cx[] = {5, 11, 11, 5}, cy[] = {5, 5, 11, 11};
            for (size_t k = 0; k < 4; k++) q.x[k] = float(b.X(at[k][0])), q.y[k] = float(b.Y(at[k][1])), q.u[k] = float(kDisc.x + cx[k]), q.v[k] = float(kDisc.y + cy[k]);
            q.color = c, b.quads.push_back(q);
        };
        const auto box = [&](double x, double y, double w, double h, Tint c) { b.Put(x, y, w, h, Cell{kDisc.x + 6, kDisc.y + 6, 4, 4}, c); };
        const double miles = s.speed * (f.metric ? kMilesPerKm : 1), red = f.redRpm / 1000.; const Tint ink = Of(kC4Orange), green = Of(kC4Green), hot = Of(kC4Hot);
        for (int i = 0; i < kC4Slices && s.speed > 0 && C4SliceMiles(i) < std::max(miles, 4.); i++) piece(C4Slice(i), green); // the band ends at 85 miles, the figures go on
        for (int i = 0; i < kC4Bars && s.rpm > 100 && (i + .5) / kC4Bars * top < std::max(revs, .2); i++) piece(C4Bar(i), Of(C4Light(i, top, red)));
        b.Digits(C4X(498), C4Y(836), 29, 50, std::to_string(std::clamp(s.speed, 0, 999)), ink, 1.28);
        b.Digits(C4X(1754), C4Y(832), 29, 50, std::to_string(std::clamp(s.rpm / 100, 0, 99)), ink, 1.28);
        const double press = s.rpm > 300 ? 20 + 45 * std::clamp(revs / top, 0., 1.) : 0; const int warm = gt2::DisplayHeat(s.coolant ? std::clamp(s.coolant, 0, 199) : 90);
        b.Digits(C4X(828), C4Y(434), 14.5, 25, std::to_string(int(std::lround(f.metric ? press * 6.895 : press))), ink, 1.3), b.Digits(C4X(1228), C4Y(434), 14.5, 25, std::to_string(warm), ink, 1.3);
        if (s.rpm <= 300) box(C4X(670), C4Y(438), 12, 27, hot); // no oil pressure
        if (s.coolant > 112) box(C4X(1069), C4Y(434), 12, 27, hot);
        const int full = std::clamp(int(std::lround(fuel * 15)), 0, 15);
        for (int i = 0; i < full; i++) box(C4X(872), C4Y(566) - 4.9 * (i + 1), 59.7, 4, full <= 2 ? hot : green);
        if (f.economyUnit) { // how far the tank goes, and what it drinks
            const auto& use = s.consumption; const double per = use.average > 0 ? use.average : use.now;
            b.Digits(C4X(848), C4Y(598), 15, 26, s.litres >= 0 && per > 0 ? std::to_string(std::clamp(int(s.litres / per * 100 * (f.metric ? 1 : kMilesPerKm)), 0, 9999)) : "--", ink, 1.3);
            b.Digits(C4X(1182), C4Y(592), 15, 26, ConsumptionText(per, f.economyUnit), ink, 1.3);
        }
        b.Digits(896, 74, 9.5, 18, figures, ink, 1.42);
        if (s.tampered) b.Put(803, 88, 4, 4, kDisc, ink);
        b.Digit(m.gear.x - 8, m.gear.y - 13, 16, 27, gear, lamp(m.gear.c));
    } else if (f.period == kZ31) {
        const auto lamp1 = [&](double x, double y, double w, double h, Tint c) { b.Put(x, y, w, h, Cell{105, 457, 6, 6}, c); };
        const Tint green = Of(kZGreen), red = {255, 60, 48};
        if (s.rpm > 100) for (int i = 0; i < kZBars; i++) { // lit up to the curve
            const double at = 454 + 15. * i; if (i && at > ZPlace(revs, top) + 1) break;
            const double y = ZY(ZCurve(at) + 8); lamp1(ZX(at - 5), y, 10 * kZ, ZY(450) - y, at >= ZPlace(f.redRpm / 1000., top) - 1 ? red : green);
        }
        const auto figures3 = [&](double x, double step, double y, double w, double h, int v) { const std::string t = std::to_string(std::clamp(v, 0, 999)); for (size_t i = 0; i < t.size(); i++) b.Digit(x + step * double(3 - t.size() + i), y, w, h, t[i], green); };
        figures3(318, 46, 103, 32, 49, s.speed), figures3(304, 20, 207, 16, 27, s.rpm / 100);
        b.Digit(577, 108, 32, 49, gear, lamp(m.gear.c));
        const auto place = [&](int i) { return ZY(304 + 10. * i); };
        const int full = std::clamp(int(std::lround(fuel * 14)), 0, 14);
        for (int i = 14 - full; i < 14; i++) lamp1(ZX(193), place(i), 34 * kZ, 7.4 * kZ, full <= 2 ? red : green);
        const auto mark = [&](double x, double share) { const int i = std::clamp(int(std::lround((1 - share) * 13)), 0, 13); lamp1(ZX(x + 5), place(i), 34 * kZ, 7.4 * kZ, green); }; // one piece of the column
        mark(1152, s.coolant ? (s.coolant - 49) / 83. : .5), mark(1258, s.rpm > 300 ? .25 + .55 * std::clamp(revs / top, 0., 1.) : 0), mark(1352, s.rpm > 300 ? .68 : .48); // volts: the alternator charges
        char time[8]; std::snprintf(time, sizeof time, "%02d%02d", int(s.hours) % 24, int(s.hours * 60) % 60);
        for (int i = 0; i < 4; i++) b.Digit(ZX(1262) + 15 * i + (i > 1 ? 7 : 0), ZY(561), 11, 19, time[i], green);
        for (const double y : {ZY(573), ZY(585)}) lamp1(ZX(1262) + 29.5, y, 2.4, 2.4, green);
        if (f.economyUnit) { // the average, and how far the tank goes
            const auto& use = s.consumption; const double per = use.average > 0 ? use.average : use.now;
            b.Written(ZX(1260), ZY(632), 23, ConsumptionText(per, f.economyUnit), green, -1);
            b.Written(ZX(1412), ZY(632), 23, s.litres >= 0 && per > 0 ? std::to_string(std::clamp(int(s.litres / per * 100 * (f.metric ? 1 : kMilesPerKm)), 0, 9999)) : "--", green, -1);
        }
        Look l{}; l.drumX = m.odo.x, l.drumY = m.odo.y, l.drumW = m.odo.size * 6 / 7, l.drumH = m.odo.size * 1.32;
        b.Drums(l, clock, s.tampered);
        if (s.tampered) b.Put(m.odo.x + m.odo.size * 3, m.odo.y - 13, 26, 26, kDot);
    } else {
        if (m.odo.kind == kDrums) {
            Look l{}; l.drumX = m.odo.x, l.drumY = m.odo.y, l.drumW = m.odo.size * 6 / 7, l.drumH = m.odo.size * 1.32; // the tenths take a seventh drum in the same window
            b.Drums(l, clock, s.tampered);
            if (s.tampered) b.Put(m.odo.x + m.odo.size * 3, m.odo.y - 13, 26, 26, kDot);
        } else if (m.odo.kind == kSegments) {
            const bool font = Lcd(f.period) || Clk(f.period) || EKl(f.period); const double w = m.odo.size * (font ? .36 : .5); // the Golf's figures are a font's
            b.Digits(m.odo.x, m.odo.y, w, m.odo.size, figures, Of(m.odo.c), font ? 2 : 1.42);
            if (s.tampered) b.Put(m.odo.x + .5, m.odo.y + m.odo.size - 5, 5, 5, kDisc, Of(m.odo.c));
        } else {
            const double wide = f.period == kImpreza || f.period == kImpreza2 || f.period == kGc8 || f.period == kGc8Sti ? 1.9 : 1.5;
            b.Written(m.odo.x, m.odo.y, m.odo.size, figures, Of(m.odo.c), 0, wide);
            const double end = m.odo.x + m.odo.size * .7 * .396 * wide * 3;
            if (s.tampered && m.odo.kind == kInk) b.Put(end + 1, m.odo.y + m.odo.size * .1, 6, 6, kDisc, Of(m.odo.c));
            else if (s.tampered) b.Put(end - 4, m.odo.y - 8, 20, 20, kDot);
        }
        if (f.period == kR34) b.Digit(489, 352, 23, 42, gear, lamp(m.gear.c)); else if (f.period == kAlfa156) { // the window between the tubes: the gear, and what it drinks
            b.Digit(m.gear.x - 10, f.economyUnit ? 222 : 238, 19, 36, gear, lamp(m.gear.c));
            if (f.economyUnit) b.Written(534, 280, 32, ConsumptionText(s.consumption.now, f.economyUnit), Of(Mul(m.gear.c, .85)), -1);
        } else if (Stuttgart(f.period)) {
            BuildStuttgart(b, f, s, m, fuel, gear);
            b.Written(m.gear.x, m.gear.y, m.gear.size, std::string(1, gear), lamp(m.gear.c));
            if (f.automatic && !(EKl(f.period) && TroubleOf(s) >= 0)) Selected(b, f.period, gear, lamp(Slk(f.period) ? m.gear.c : EKl(f.period) ? C(255, 255, 255) : m.gear.c));
        } else if (Munich(f.period)) {
            BuildMunich(b, f, s, m);
            const double h = m.gear.size * .7; b.Digit(m.gear.x - h * .28, m.gear.y - h / 2, h * .56, h, gear, lamp(m.gear.c));
            if (f.automatic && SelectorOf(f.period)) Selected(b, f.period, gear, lamp(m.gear.c));
        } else if (f.automatic && SelectorOf(f.period) && !Lcd(f.period)) {
            Selected(b, f.period, gear, lamp(f.period == kSupraWhite ? C(206, 24, 30) : f.period == kE46 || f.period == kTt ? m.gear.c : C(70, 255, 180)));
            if (f.period == kE46 && gear != 'N' && gear != 'R') b.Digit(540, 104.5, 13, 20, gear, lamp(m.gear.c));
            if (f.period == kTt) b.Written(m.gear.x, m.gear.y, m.gear.size, std::string(1, gear), lamp(m.gear.c));
            if (Supra(f.period) && gear != 'N' && gear != 'R') b.Written(500, 341, 24, std::string(1, gear), lamp(m.gear.c));
        }
        else if (f.period == kE36 || f.period == kE46 || E39(f.period) || Z33(f.period) || Evo(f.period)) b.Digit(m.gear.x - 8, m.gear.y - 12, 16, 24, gear, lamp(m.gear.c)); else b.Written(m.gear.x, m.gear.y, m.gear.size, std::string(1, gear), lamp(m.gear.c));
        if (f.automatic && Lcd(f.period)) Selected(b, f.period, gear, lamp(m.gear.c));
        if (Golf(f.period) && f.economyUnit) { // now, and under it the average
            b.Written(536, 246, 24, ConsumptionText(s.consumption.now, f.economyUnit), Of(Mul(m.gear.c, .8)), -1);
            b.Written(524, 277, 28, ConsumptionText(s.consumption.average > 0 ? s.consumption.average : s.consumption.now, f.economyUnit), Of(m.gear.c), -1);
        }
        if (f.period >= kGolf1 && f.period <= kGolf1G) { // the small display: what it drinks, or the clock
            const Tint c = Of(C(26, 32, 22));
            if (f.period == kGolf1 && f.economyUnit) b.Digits(506, 286, 15, 26, ConsumptionText(s.consumption.average > 0 ? s.consumption.average : s.consumption.now, f.economyUnit), c, 1.42);
            else {
                char time[8]; std::snprintf(time, sizeof time, "%02d%02d", int(s.hours) % 24, int(s.hours * 60) % 60);
                b.Digits(537, 286, 13, 24, time, c, 1.7), b.Put(498.5, 292, 3.4, 3.4, kDisc, c), b.Put(498.5, 301, 3.4, 3.4, kDisc, c);
            }
        }
        if (f.period == kGolf5 && f.economyUnit) b.Written(478, 250, 36, ConsumptionText(s.consumption.average > 0 ? s.consumption.average : s.consumption.now, f.economyUnit), Of(m.gear.c), -1);
        if (Z33(f.period)) { // under the odometer what it drinks, or the clock
            const Tint c = Of(m.odo.c);
            if (f.economyUnit) b.Written(810, 363.5, 23, ConsumptionText(s.consumption.average > 0 ? s.consumption.average : s.consumption.now, f.economyUnit), c, -1);
            else {
                char time[8]; std::snprintf(time, sizeof time, "%02d%02d", int(s.hours) % 24, int(s.hours * 60) % 60);
                b.Digits(828, 355, 8, 15, time, c, 1.75), b.Put(799, 359, 2.4, 2.4, kDisc, c), b.Put(799, 365, 2.4, 2.4, kDisc, c);
            }
        }
        if (E39(f.period)) { // what it drinks, the oil, and the lamps of a cold engine
            const Tint c = Of(m.odo.c); const double red = f.redRpm / 1000.;
            if (f.economyUnit) b.Written(530, 387, 25, ConsumptionText(s.consumption.average > 0 ? s.consumption.average : s.consumption.now, f.economyUnit), c, -1);
            b.Written(574, 415, 29, std::to_string(gt2::DisplayHeat(s.coolant ? std::clamp(s.coolant, 0, 199) : 90)), c, -1);
            for (int i = int(std::ceil(WarmFrom(s.coolant) * kWarmLamps)); i < kWarmLamps; i++) {
                const auto a = WarmLamp(m, i, red, top); const double at[4][2] = {{a[0], 129}, {a[1], 129}, {a[1], 121}, {a[0], 121}}; GaugeQuad q;
                for (size_t k = 0; k < 4; k++) q.x[k] = float(b.X(m.revs.x + std::sin(at[k][0] / kDeg) * at[k][1])), q.y[k] = float(b.Y(m.revs.y - std::cos(at[k][0] / kDeg) * at[k][1])), q.u[k] = 108, q.v[k] = 460;
                q.color = i * 2 < kWarmLamps ? Tint{255, 120, 40} : Tint{255, 60, 40}; b.quads.push_back(q);
            }
        }
        if (f.period == kIbiza) { // the clock, and what it drinks
            char time[8]; std::snprintf(time, sizeof time, "%02d%02d", int(s.hours) % 24, int(s.hours * 60) % 60);
            b.Digits(346, 322, 6, 16.5, time, Of(m.odo.c), 2.35), b.Put(317, 326, 2.4, 2.4, kDisc, Of(m.odo.c)), b.Put(317, 332, 2.4, 2.4, kDisc, Of(m.odo.c));
            if (f.economyUnit) b.Written(546, 226, 26, ConsumptionText(s.consumption.average > 0 ? s.consumption.average : s.consumption.now, f.economyUnit), Of(m.gear.c), -1);
        }
        if (f.period == kE36 && f.economyUnit && s.consumption.AtNeedle() >= 0) { // only the tip of its needle shows
            const double a = FootAngle(s.consumption.AtNeedle(), f.economyUnit), si = std::sin(a / kDeg), co = -std::cos(a / kDeg), r = FootR(a); GaugeQuad q;
            const double at[4][2] = {{r, -2}, {r, 2}, {86, 2.6}, {86, -2.6}};
            for (size_t i = 0; i < 4; i++) q.x[i] = float(b.X(m.revs.x + si * at[i][0] - co * at[i][1])), q.y[i] = float(b.Y(m.revs.y + co * at[i][0] + si * at[i][1])), q.u[i] = float(kDisc.x + 8), q.v[i] = float(kDisc.y + 8);
            q.color = Of(m.hand.c), b.quads.push_back(q);
        }
        if (Later(f.period)) { // the clocks and the computers of their displays
            const double per = s.consumption.average > 0 ? s.consumption.average : s.consumption.now; const bool counts = f.economyUnit != 0;
            const std::string use = ConsumptionText(per, f.economyUnit), range = s.litres >= 0 && per > 0 ? std::to_string(std::clamp(int(s.litres / per * 100 * (f.metric ? 1 : kMilesPerKm)), 0, 9999)) : "--";
            const auto time = [&](double x, double y, double h, Tint c) { // its middle
                char text[8]; std::snprintf(text, sizeof text, "%02d%02d", int(s.hours) % 24, int(s.hours * 60) % 60); const double w = h * .5;
                b.Digits(x + 2 * w * 1.42 + h * .15, y - h / 2, w, h, std::string(text).substr(2), c, 1.42), b.Digits(x - h * .15, y - h / 2, w, h, std::string(text).substr(0, 2), c, 1.42);
                for (const double at : {-.26, .14}) b.Put(x - h * .03, y + h * at, h * .13, h * .13, kDisc, c);
            };
            if (f.period == kLegacy) time(692, 352, 15, Of(m.odo.c));
            if (f.period == kP306) time(492, 371, 20, Of(m.odo.c));
            if (f.period == kRx8) b.Digits(590, 291, 28, 50, std::to_string(std::clamp(s.speed, 0, 999)), Of(m.gear.c), 1.36);
            if (C4(f.period)) { // the speed and the tank on the display
                const Tint c = Of(m.odo.c); const bool first = f.period == kC4; const double low = first ? 207 : 263; const int full = std::clamp(int(std::lround(fuel * 10)), 0, 10);
                b.Digits(541, first ? 217 : 149, 25, 45, std::to_string(std::clamp(s.speed, 0, 999)), c, 1.36);
                for (int i = 0; i < full; i++) b.Put(516, low - 5.6 * (i + 1), 26, 4.2, Cell{kDisc.x + 6, kDisc.y + 6, 4, 4}, c);
            }
            if (f.period == kTt) {
                const Tint c = Of(m.gear.c); time(238, 366, 15, c);
                if (counts) b.Written(513, 234, 27, use, c, -1), b.Written(513, 264, 27, range, c, -1); else time(500, 246, 26, c);
            }
            if (f.period == kGolf2) { const Tint c = Of(m.gear.c); if (counts) b.Digits(560, 318, 17, 32, use, c, 1.36); else time(520, 334, 24, c); }
            if (Audi(f.period)) { const Tint c{225, 232, 255}; if (counts) b.Written(528, 192, 30, use, c, -1), b.Written(528, 217, 24, range, c, -1); else time(500, 204, 22, c); }
        }
        if (FootUse(f.period) && f.economyUnit && s.consumption.AtNeedle() >= 0) { // only the tip of its needle shows
            const double a = FootTurn(s.consumption.AtNeedle()), si = std::sin(a / kDeg), co = -std::cos(a / kDeg), r = m.revs.out - 4, r0 = m.revs.r * .76; GaugeQuad q;
            const double at[4][2] = {{r, -1.5}, {r, 1.5}, {r0, 2.4}, {r0, -2.4}};
            for (size_t i = 0; i < 4; i++) q.x[i] = float(b.X(m.revs.x + si * at[i][0] - co * at[i][1])), q.y[i] = float(b.Y(m.revs.y + co * at[i][0] + si * at[i][1])), q.u[i] = float(kDisc.x + 8), q.v[i] = float(kDisc.y + 8);
            q.color = Of(m.hand.c), b.quads.push_back(q);
        }
        if (f.period == kPorsche) {
            const std::string speed = std::to_string(std::clamp(s.speed, 0, 999));
            b.Written(462, 340, 58, speed, Of(m.gear.c));
            if (f.economyUnit) b.Written(757, 361, 17, ConsumptionText(s.consumption.now, f.economyUnit), Of(m.gear.c), -1);
        }
        const auto hub = [&](double x, double y, double r, int at, double as) { const double w = as > 0 ? 66 * r / as : 0; if (w > 0) b.Put(x - w / 2, y - w / 2, w, w, HubCell(at)); };
        const auto hand = [&](int i, double x, double y, double a) { b.Turned(x, y, a, HandCell(i), HandCell(i).w / 2., kHandPivot); };
        const double load = std::clamp(revs / top, 0., 1.);
        for (size_t i = 0; i < m.smalls.size(); i++) if (const Small& n = m.smalls[i]; n.r > 0 && (n.kind != kUse || f.economyUnit)) {
            const double share = n.kind == kFuel ? fuel : n.kind == kTemp ? heat : n.kind == kOil ? s.rpm > 300 ? .25 + .55 * load : 0 : n.kind == kUse ? UseShare(s.consumption.AtNeedle(), f.economyUnit) : n.kind == kOilHeat ? std::clamp((s.coolant ? s.coolant - 50 : 40) / 100., 0., 1.) : n.kind == kHour ? std::fmod(s.hours, 12) / 12 : n.kind == kBoost ? std::clamp((s.boost / .933 + 1) / 2, 0., 1.) : 0;
            const double over = std::max(0., kHandPivot - n.r - 8); const Cell c = HandCell(2 + int(i)); // without the empty part beyond its tip
            b.Turned(n.x, n.y, n.a0 + (n.a1 - n.a0) * share, Cell{c.x, c.y + int(over), c.w, c.h - int(over)}, c.w / 2., kHandPivot - int(over)), hub(n.x, n.y, n.hub, 2, m.smalls[0].hub);
        }
        if (!SpeedInFigures(f.period)) hand(0, m.speed.x, m.speed.y, At(m.speed, s.speed, f.speedTop)), hub(m.speed.x, m.speed.y, m.hand.hub, 0, m.hand.hub);
        hand(1, m.revs.x, m.revs.y, ClockOnly(f.period) ? std::fmod(s.hours, 1) * 360 : At(m.revs, revs, top)), hub(m.revs.x, m.revs.y, m.revHand.hub, 1, m.revHand.hub);
    }
    if (m.trip.r <= 0 || !f.economyUnit) return;
    const double x0 = kTripX, y0 = TripY(m), k = kTripSize; const Tint c = Of(m.trip); const auto& use = s.consumption;
    b.Put(x0, y0, kTripW * k, kTripH * k, TripCell(f.period));
    const auto text = [&](double x, double y, double size, const std::string& t) { b.Written(x0 + x * k, y0 + y * k, size * k, t, c, -1, 1.5); };
    char litres[16] = "--";
    if (s.litres >= 0) std::snprintf(litres, sizeof litres, "%.1f", f.economyUnit == 3 ? s.litres / 3.785 : s.litres);
    const double per = use.average > 0 ? use.average : use.now;
    text(146, 63, 48, litres), text(268, 63, 48, ConsumptionText(use.now, f.economyUnit));
    text(131, 106, 23, s.litres >= 0 && per > 0 ? std::to_string(std::clamp(int(s.litres / per * 100 * (f.metric ? 1 : kMilesPerKm)), 0, 9999)) : "--");
    text(268, 106, 23, ConsumptionText(use.average, f.economyUnit));
}
} // namespace

void Build(std::vector<GaugeQuad>& quads, const GaugeFace& f, const GaugeState& s) {
    Parts b{quads, f.period};
    const double fuel = s.tankShare < 0 ? 1 : std::clamp(s.tankShare, 0., 1.), heat = s.coolant ? std::clamp((s.coolant - 55) / 70., 0., 1.) : .5; // 90 degrees = the middle
    const double clock = std::max(0., s.odometer) * (f.metric ? 1 : kMilesPerKm), top = f.thousands * 1000.;
    const char gear = s.gear < 0 ? 'N' : s.gear == 0 ? 'R' : char('0' + std::min(s.gear, 9));
    const auto lamp = [&](Rgb c) { return s.slip ? Tint{255, 60, 48} : Of(s.clutch ? c : Mul(c, .45)); }; // the gear: as in the other gauges
    const int shown = std::min(kH, kFeet[f.period].edge - kFeet[f.period].cut + 8);
    b.Put(0, 0, kW, shown, Cell{0, kRow, kW, shown});
    if (f.automatic && !SelectorOf(f.period)) Column(b, f, s, gear);
    if (f.period >= kPorsche) return BuildModel(b, f, s, fuel, heat, clock, gear);
    const Look& l = kLooks[f.period];
    if (f.period == kLexus) {
        char figures[16];
        std::snprintf(figures, sizeof figures, "%06d", int(clock) % 1000000);
        const Tint ink = Of(kLexLcdInk);
        b.Digits(916, 285, 11, 20, figures, ink, 1.7);
        if (s.tampered) b.Put(919, 282, 6, 6, kDisc, ink);
        if (f.automatic) Selected(b, kLexus, gear, lamp(C(255, 96, 60)));
        b.Digit(247, 374, 13.5, 32, gear, s.slip ? Tint{200, 0, 0} : s.clutch ? ink : Tint{105, 103, 88});
        const double litres = f.economyUnit ? s.consumption.AtNeedle() : -1;
        const double use = litres < 0 ? 0 : f.economyUnit > 1 ? (f.economyUnit == 2 ? 282.481 : 235.215) / std::max(litres, .1) / 60 : litres / 20;
        b.Needle(kLexSmall[0][0], kLexSmall[0][1], LexSmall(f.economyUnit > 1 ? use : 1 - use), false, false);
        b.Needle(kLexSmall[1][0], kLexSmall[1][1], LexSmall(13.8 / 18), false, false); // the alternator charges
        b.Needle(kLexSmall[2][0], kLexSmall[2][1], LexSmall(heat), false, false);
        b.Over(kLexRevX, kLexRevY, LexRevs(s.rpm, top), 166, 1, .95), b.Over(kLexTankX, kLexTankY, 92 - fuel * 98, 96, 1, .95), b.Over(kLexX, kLexY, LexSpeed(s.speed, f.speedTop), 232, 1.25, 1.28);
        return;
    }
    if (f.period == kAlfa) {
        char figures[16];
        std::snprintf(figures, sizeof figures, "%06d", int(clock) % 1000000);
        b.Digits(332, 377, 6.1, 15.4, figures, Of(kAlfaLit), 1.7);
        if (s.tampered) b.Put(333.5, 377.5, 16, 16, kDot);
        if (f.economyUnit) b.Digit(525, 289, 19.8, 50, gear, lamp(kAlfaLit)), b.Digits(500, 353, 9, 22, ConsumptionText(s.consumption.now, f.economyUnit), Of(kAlfaLit), 1.6);
        else b.Digit(520, 303, 23, 58, gear, lamp(kAlfaLit));
        b.Needle(kAlfaSmallX[0], kAlfaSmallY, 180 - fuel * 180, false), b.Needle(kAlfaSmallX[1], kAlfaSmallY, s.coolant ? -180 + 180 * std::clamp((s.coolant - 50) / 80., 0., 1.) : -90, false);
        b.Needle(l.x[0], l.y, AlfaTurn(s.speed, f.speedTop), true), b.Needle(l.x[1], l.y, AlfaTurn(s.rpm, top), true);
        return;
    }
    if (f.period != k90s) {
        b.Drums(l, clock, s.tampered);
        if (s.tampered) b.Put(l.drumX + 3.5 * l.drumW + (f.period == k80s ? 23 : 19) - 15, l.drumY - 15, 30, 30, kDot);
    } else {
        const Tint ink{26, 9, 0};
        b.Digits(k36X[0] + 56, k36Y + 82, 14, 26, std::to_string(int(clock) % 1000000), ink, 1.36);
        if (s.tampered) b.Put(k36X[0] + 59, k36Y + 99, 10, 10, kDisc, ink);
        b.Digit(483, 375, 30, 48, gear, s.slip ? Tint{200, 0, 0} : s.clutch ? ink : Tint{150, 74, 14});
        if (f.economyUnit && s.consumption.AtNeedle() >= 0) { // only its tip shows
            const double a = FootAngle(s.consumption.AtNeedle(), f.economyUnit), si = std::sin(a / kDeg), co = -std::cos(a / kDeg);
            GaugeQuad q;
            const double at[4][2] = {{168, -2}, {168, 2}, {122, 3.5}, {122, -3.5}};
            for (size_t i = 0; i < 4; i++) q.x[i] = float(b.X(k36X[1] + si * at[i][0] - co * at[i][1])), q.y[i] = float(b.Y(k36Y + co * at[i][0] + si * at[i][1])), q.u[i] = float(kDisc.x + 8), q.v[i] = float(kDisc.y + 8);
            q.color = Of(kSignal);
            quads.push_back(q);
        }
    }
    if (f.period == k80s) {
        const double part = std::ceil(std::clamp(double(s.speed) / f.speedTop, 0., 1.) * kSlices - 1e-6) / kSlices, revs = std::ceil(std::clamp(s.rpm / top, 0., 1.) * kSlices - 1e-6) / kSlices;
        const double from = 434.5 - 366 * part - kSpeedAt[1], to = kSpeedBand.h; // from the bottom up to the last lit slice
        const double cut = std::max(0., from);
        if (part > 0) b.Put(kSpeedAt[0], kSpeedAt[1] + cut, kSpeedBand.w, to - cut, kSpeedBand.x, kSpeedBand.y + cut, kSpeedBand.w, to - cut);
        const double wide = std::min(double(kRevBand.w), Sweep80::RevX(revs) - 1 - kRevAt[0]);
        if (revs > 0) b.Put(kRevAt[0], kRevAt[1], wide, kRevBand.h, kRevBand.x, kRevBand.y, wide, kRevBand.h);
        for (const auto& [share, cell, x] : {std::tuple{fuel, kFuelBars, 442.}, std::tuple{heat, kTempBars, 565.}})
            if (const int n = int(std::lround(share * kBars)); n > 0) { const double h = std::min(142., n * 16. - 2); b.Put(x, 207 - h, 42, h, cell.x, cell.y + 142 - h, 42, h); }
        b.Digits(352, 318, 45, 88, std::to_string(std::clamp(s.speed, 0, 999)), Of(kAmber));
        b.Digits(938, 330, 40, 74, std::to_string(std::clamp(s.rpm, 0, 99900) / 100), Of(s.rpm >= f.redRpm ? kHot : kAmber));
        b.Digit(416, 262, 44, 80, gear, lamp(kLime));
        if (f.economyUnit) b.Digits(617, 284, 29, 56, ConsumptionText(s.consumption.now, f.economyUnit), s.consumption.now < 0 ? Of(kTeal) : ConsumptionColour(s.consumption.now, s.consumption.hard, .3, 1.05));
        return;
    }
    if (f.period == k60s) {
        const int i = s.gear < 0 ? 10 : s.gear == 0 ? 9 : std::min(s.gear, 9) - 1;
        const Cell c = GearCell(i);
        b.Put(500 - c.w / 2., 98 - c.h / 2., c.w, c.h, c, lamp(kCream));
        b.Needle(500, 402, 140 - heat * 104, false), b.Needle(500, 402, -140 + fuel * 104, false);
    } else if (f.period == k70s) {
        b.Digit(k70X[1] - 15, k70Y + 69, 27, 44, gear, lamp({1, .13, .06}));
        b.Needle(500, 162, -56 + fuel * 112, false), b.Needle(500, 394, -56 + heat * 112, false);
    } else if (f.period == k90s) b.Needle(74, 404, -68 + fuel * 136, false), b.Needle(926, 404, -68 + heat * 136, false);
    else {
        b.Digit(436, 352, 34, 62, gear, lamp({1, .30, .10}));
        if (f.economyUnit) b.Digits(568, 352, 23, 44, ConsumptionText(s.consumption.now, f.economyUnit), Of({1, .30, .10}));
        b.Needle(500, 146, -62 + heat * 124, false), b.Needle(500, 280, -62 + fuel * 124, false);
    }
    b.Needle(l.x[0], l.y, Turn(s.speed, f.speedTop, l.sweep), true), b.Needle(l.x[1], l.y, Turn(s.rpm, top, l.sweep), true);
}

} // namespace gt2view::period
