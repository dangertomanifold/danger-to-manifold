#include "gt2view/period_gauges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <string_view>
#include <tuple>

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
    std::map<int, Glyph> glyphs{};
    const Glyph& Get(int c) {
        auto [it, fresh] = glyphs.try_emplace(c);
        if (fresh)
            for (int i = 0; i < baked.count; i++)
                if (const auto& from = baked.glyphs[i]; from.code == char(c)) {
                    Glyph& g = it->second;
                    g.w = from.width, g.h = from.height, g.x0 = from.left, g.y0 = from.top - int(kCap), g.advance = double(from.advance);
                    for (int k = 0; k < g.w * g.h; k++) { const char h = baked.coverage[from.offset + uint32_t(k)]; g.px.push_back(uint8_t((h <= '9' ? h - '0' : h - 'a' + 10) * 17)); }
                }
        return it->second;
    }
};
struct Fonts { Font geo{period_font::kGeo}, wide{period_font::kWide}, sans{period_font::kSans}, din{period_font::kDin}; };
struct Dials { double speedTop, rpmTop, redRpm; bool metric; int unit; };
constexpr const char* kUnitNames[] = {"", "l/100 km", "UK mpg", "US mpg"};
constexpr double kMilesPerKm = 1 / 1.609344;
struct Painter { // premultiplied floats
    int w, h; double k, ox = 0, oy = 0; std::vector<std::array<float, 4>> px;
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
        double x = cx - Width(f, s, cap, track) / 2; const double m = kCap / cap, base = cy + cap / 2;
        constexpr int n = 3; // samples across
        for (unsigned char ch : s) {
            const auto& g = f.Get(ch); const double gx = x + g.x0 / m, gy = base + g.y0 / m;
            for (int j = std::max(0, int((gy + oy) * k) - 1); j <= std::min(h - 1, int((gy + g.h / m + oy) * k) + 1); j++)
                for (int i = std::max(0, int((gx + ox) * k) - 1); i <= std::min(w - 1, int((gx + g.w / m + ox) * k) + 1); i++) {
                    double a = 0; for (int q = 0; q < n * n; q++) a += Sample(g, ((i + (q % n + .5) / n) / k - ox - gx) * m, ((j + (q / n + .5) / n) / k - oy - gy) * m);
                    if (a > 0) Over(px[size_t(j) * w + i], c, a / (n * n) * alpha);
                }
            x += g.advance / m + track;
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
                           {{k36X[0], k36X[1]}, k36Y, k36R, k36Sweep, k36R - 18, k36X[0], k36Y, 0, 0}, {{kVagX[0], kVagX[1]}, kVagY, kVagR, kVagSweep, kVagR - 24, kVagX[0], kVagY + 118, 23, 35}};

void PaintParts(Style style, const Dials& s, Fonts& F, std::vector<uint32_t>& atlas, int width) {
    const auto store = [&](const Painter& p, const Cell& c) { Store(p, atlas, width, c.x, c.y); };
    if (style != k90s) {
        const DrumLook l = style == k60s ? DrumLook{{.03, .03, .03}, {.96, .94, .86}, {.93, .91, .83}, {.05, .05, .05}} : style == k70s ? DrumLook{{.04, .05, .045}, {.72, 1, .82}, {.86, .34, .06}, {.04, .02, 0}}
                         : style == k80s ? DrumLook{{.05, .05, .055}, {.9, .9, .88}, {.88, .88, .86}, {.06, .06, .06}} : DrumLook{{.035, .035, .035}, {.93, .95, .9}, {.92, .93, .9}, {.8, .06, .04}};
        Font& f = style == k60s ? F.geo : style == k90sVag ? F.din : F.sans;
        const Look& look = kLooks[style];
        const double cell = DrumR(look.drumH) * 36 / kDeg, cap = look.drumH * .6 * kDigitH / cell;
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
            Seg7(p, kSegX, kSegY, kSegW, kSegH, "0123456789NR-"[i], {1, 1, 1}, 0);
            if (style != k90s) p.Bloom(4, .5); // a display is lit from behind, the others shine themselves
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
    // Needles point up, their shadow falls to the right below.
    const double tip = kLooks[style].tip, small = style == k60s ? 62 : style == k70s ? 74 : style == k90s ? 54 : 60;
    const auto needle = [&](const Cell& c, double pivot, double r, double w, bool big) {
        Painter p(c.w, c.h);
        const double x = c.w / 2.;
        const auto spoke = [&](double from, double to, double w0, double w1, Rgb colour, double alpha = 1, double dx = 0) { p.Spoke(x + dx, pivot, 0, from, to, w0, w1, colour, alpha); };
        if (style == k60s) spoke(big ? -r * .2 : 0, r - 2, w * 1.5, w * .6, {0, 0, 0}, .3, 3), spoke(big ? -r * .22 : 0, r, w * 1.5, w * .45, {.97, .96, .92});
        else if (style == k70s) spoke(0, r - 2, w, w * .7, {0, 0, 0}, .3, 3), spoke(0, r, w, w * .62, kTube), spoke(0, r, w * .25, w * .2, {1, .74, .35});
        else spoke(0, r - 2, w, w * .6, {0, 0, 0}, .3, 3), spoke(0, r, w, w * .5, style == k90s ? kSignal : kRedNeedle);
        store(p, c);
    };
    needle(kNeedle, kPivot, tip, style == k60s ? 6 : style == k90s ? 9 : 10, true), needle(kSmallNeedle, kSmallPivot, small, style == k60s ? 5 : 7, false);
    const auto hub = [&](const Cell& c, double r) {
        Painter p(c.w, c.h);
        const double x = c.w / 2.;
        if (style == k60s) Hub(p, x, x, r, {.18, .18, .2}, {.95, .96, 1}), Hub(p, x, x, r * .45, {.45, .45, .48}, {1, 1, 1});
        else Hub(p, x, x, r, {.02, .02, .02}, {.21, .22, .22});
        store(p, c);
    };
    hub(kHub, style == k60s ? 20 : style == k70s ? 30 : style == k90s ? 29 : 33), hub(kSmallHub, style == k60s ? 12 : 14);
}

using Tint = std::array<uint8_t, 3>;
Tint Of(Rgb c) { return {uint8_t(std::lround(c.r * 255)), uint8_t(std::lround(c.g * 255)), uint8_t(std::lround(c.b * 255))}; }

struct Parts { // places the pieces: cluster units in, the HUD's layout out
    std::vector<GaugeQuad>& quads;
    void Put(double x, double y, double w, double h, double u, double v, double uw, double vh, Tint c = {255, 255, 255}) {
        GaugeQuad q;
        const float x0 = float(X(x)), x1 = float(X(x + w)), y0 = float(Y(y)), y1 = float(Y(y + h)), u0 = float(u), u1 = float(u + uw), v0 = float(v), v1 = float(v + vh);
        q.x = {x0, x1, x1, x0}, q.y = {y0, y0, y1, y1}, q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1}, q.color = c;
        quads.push_back(q);
    }
    void Put(double x, double y, double w, double h, const Cell& c, Tint tint = {255, 255, 255}) { Put(x, y, w, h, c.x, c.y, c.w, c.h, tint); }
    void Needle(double x, double y, double angle, bool big) {
        const Cell& c = big ? kNeedle : kSmallNeedle;
        const double s = std::sin(angle / kDeg), k = std::cos(angle / kDeg), up = big ? kPivot : kSmallPivot, down = c.h - up, h = c.w / 2.;
        GaugeQuad q;
        const double cx[] = {-h, h, h, -h}, cy[] = {-up, -up, down, down};
        for (size_t i = 0; i < 4; i++) q.x[i] = float(X(x + cx[i] * k - cy[i] * s)), q.y[i] = float(Y(y + cx[i] * s + cy[i] * k));
        const float u0 = float(c.x), u1 = float(c.x + c.w), v0 = float(c.y), v1 = float(c.y + c.h);
        q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1};
        quads.push_back(q);
        const Cell& hub = big ? kHub : kSmallHub;
        Put(x - hub.w / 2., y - hub.h / 2., hub.w, hub.h, hub);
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
            if (s[i] == '.') { Put(x - w * .02 - h * .07, y + h * .87, h * .14, h * .14, kDisc, tint), x -= w * .16; continue; }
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
} // namespace

int Year(int year) { return year <= 0 || year >= 100 ? year : year + (year < 30 ? 2000 : 1900); }

Style StyleOf(int year, bool vag) {
    return year <= 0 || year >= 2000 ? kNone : year < 1970 ? k60s : year < 1980 ? k70s : year < 1990 ? k80s : vag ? k90sVag : k90s;
}

Round Tach(const GaugeFace& f) {
    if (f.period <= kNone || f.period > k90sVag || f.period == k80s) return {};
    const Look& l = kLooks[f.period];
    return {X(l.x[1]), Y(l.y), l.r * kScale};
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
    default:
        FaceVag(p, F, s, kSolid), window({.10, .10, .105});
        p.Box(426, 334, 148, 108, 8, Rgb{.13, .018, .012});
        if (s.unit) p.Text(F.din, 531, 418, 12, kUnitNames[s.unit], {1, .30, .10});
        break;
    }
    Store(p, atlas, width, 0, kRow);
    PaintParts(Style(f.period), s, F, atlas, width);
}

void Build(std::vector<GaugeQuad>& quads, const GaugeFace& f, const GaugeState& s) {
    Parts b{quads};
    const Look& l = kLooks[f.period];
    const double fuel = s.tankShare < 0 ? 1 : std::clamp(s.tankShare, 0., 1.), heat = s.coolant ? std::clamp((s.coolant - 55) / 70., 0., 1.) : .5; // 90 degrees = the middle
    const double clock = std::max(0., s.odometer) * (f.metric ? 1 : kMilesPerKm), top = f.thousands * 1000.;
    const char gear = s.gear < 0 ? 'N' : s.gear == 0 ? 'R' : char('0' + std::min(s.gear, 9));
    const auto lamp = [&](Rgb c) { return s.slip ? Tint{255, 60, 48} : Of(s.clutch ? c : Mul(c, .45)); }; // the gear: as in the other gauges
    b.Put(0, 0, kW, kH, Cell{0, kRow, kW, kH});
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
            for (size_t i = 0; i < 4; i++) q.x[i] = float(X(k36X[1] + si * at[i][0] - co * at[i][1])), q.y[i] = float(Y(k36Y + co * at[i][0] + si * at[i][1])), q.u[i] = float(kDisc.x + 8), q.v[i] = float(kDisc.y + 8);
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
