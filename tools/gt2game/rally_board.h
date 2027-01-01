#pragma once
// The drawing board of the rally pages: stickers on a white car. White leaning plates with a dark border and a hard shadow, heavy italic
// letters, and swooshes of teal, violet and blue. Everything is an outline in the units of a 1920 x 1080 screen, filled at the size the
// picture has, so it is sharp at any resolution. Straight alpha, clear to begin with.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gt2formats/semi_auto.h"
#include "gt2formats/translate.h"

namespace gt2game::rally {
namespace font {
struct Glyph { uint16_t code; int16_t advance; uint16_t first, count; };
struct Kern { uint16_t a, b; int16_t by; };
struct Face { int cap; const Glyph* glyphs; int count; const int16_t* points; const Kern* kerns; int kernCount; };
#include "rally_font.inc"
} // namespace font
#include "rally_icons.inc"

using Ink = uint32_t; // red in the low byte, alpha in the high one
constexpr Ink Rgb(int r, int g, int b, int a = 255) { return uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16 | uint32_t(a) << 24; }
inline constexpr Ink kWhite = Rgb(255, 255, 255), kDark = Rgb(17, 20, 28), kBlue = Rgb(20, 89, 230), kRed = Rgb(236, 42, 48), kTeal = Rgb(18, 181, 176),
                     kViolet = Rgb(91, 53, 201), kYellow = Rgb(255, 197, 31), kGreen = Rgb(23, 163, 74), kSilver = Rgb(201, 208, 219), kBronze = Rgb(217, 130, 60),
                     kGrey = Rgb(91, 99, 114), kPale = Rgb(215, 221, 231), kDots = Rgb(211, 218, 230), kShade = Rgb(17, 20, 28, 205);
inline constexpr double kLean = .176; // ten degrees, of the plates and of the letters on them

inline uint32_t pages = 0; // counts the pictures sent to SceneRenderer::kHdMenuTexelBase, the one place all of them use

struct Point { double x, y; };
using Shape = std::vector<Point>; // closed

struct Board {
    int W, H;
    double unit; // pixels for one unit of the 1920 x 1080 screen
    std::vector<uint32_t> px;
    double clip[4]; // in pixels

    Board(double w, double h, double scale) : W(int(std::ceil(w * scale))), H(int(std::ceil(h * scale))), unit(scale), px(size_t(W) * size_t(H)) { Everywhere(); }
    void Everywhere() { clip[0] = clip[1] = 0, clip[2] = W, clip[3] = H; }
    void Only(double x, double y, double w, double h) { clip[0] = std::max(0., x * unit), clip[1] = std::max(0., y * unit), clip[2] = std::min(double(W), (x + w) * unit), clip[3] = std::min(double(H), (y + h) * unit); }

    void Blend(int x, int y, Ink c, double a) {
        uint32_t& d = px[size_t(y) * size_t(W) + size_t(x)];
        a *= double(c >> 24) / 255;
        if (a <= 0) return;
        if (a >= .999) { d = c | 0xFF000000u; return; }
        const double under = double(d >> 24) / 255 * (1 - a), all = a + under;
        uint32_t out = uint32_t(std::lround(all * 255)) << 24;
        for (int s = 0; s < 24; s += 8) out |= uint32_t(std::lround((double(c >> s & 255) * a + double(d >> s & 255) * under) / all)) << s;
        d = out;
    }
    // Fills outlines given in units. The winding decides what is inside, or with `holes` every second line.
    void Fill(const std::vector<Shape>& shapes, Ink c, bool holes = false) {
        edges_.clear();
        double low = 1e9, high = -1e9, left = 1e9, right = -1e9;
        for (const Shape& s : shapes)
            for (size_t i = 0; i < s.size(); i++) {
                Point a = s[i], b = s[(i + 1) % s.size()];
                a.x *= unit, a.y *= unit, b.x *= unit, b.y *= unit;
                low = std::min(low, a.y), high = std::max(high, a.y), left = std::min(left, a.x), right = std::max(right, a.x);
                if (a.y == b.y) continue;
                edges_.push_back(a.y < b.y ? Side{a.x, a.y, b.x, b.y, 1} : Side{b.x, b.y, a.x, a.y, -1});
            }
        const int y0 = int(std::floor(std::max(low, clip[1]))), y1 = int(std::ceil(std::min(high, clip[3]))), x0 = int(std::floor(std::max(left, clip[0]))), x1 = int(std::ceil(std::min(right, clip[2])));
        if (y0 >= y1 || x0 >= x1) return;
        std::sort(edges_.begin(), edges_.end(), [](const Side& a, const Side& b) { return a.y0 < b.y0; });
        constexpr int kRows = 5; // lines looked at in one row of pixels
        std::vector<double> cover(size_t(x1 - x0) + 1);
        std::vector<std::pair<double, int>> cuts;
        for (int y = y0; y < y1; y++) {
            std::fill(cover.begin(), cover.end(), 0.);
            for (int k = 0; k < kRows; k++) {
                const double at = y + (k + .5) / kRows;
                if (at < clip[1] || at >= clip[3]) continue;
                cuts.clear();
                for (const Side& e : edges_) {
                    if (e.y0 > at) break;
                    if (e.y1 > at) cuts.push_back({e.x0 + (e.x1 - e.x0) * (at - e.y0) / (e.y1 - e.y0), e.way});
                }
                std::sort(cuts.begin(), cuts.end());
                int wind = 0;
                for (size_t i = 0; i + 1 < cuts.size(); i++) {
                    wind += holes ? 1 : cuts[i].second;
                    if (holes ? !(wind & 1) : !wind) continue;
                    const double from = std::max(cuts[i].first, clip[0]) - x0, to = std::min(cuts[i + 1].first, clip[2]) - x0;
                    if (from >= to) continue;
                    const int a = int(from), b = int(to);
                    if (a == b) { cover[size_t(a)] += to - from; continue; }
                    cover[size_t(a)] += a + 1 - from;
                    for (int x = a + 1; x < b; x++) cover[size_t(x)] += 1;
                    cover[size_t(b)] += to - b;
                }
            }
            for (int x = x0; x < x1; x++) if (const double a = cover[size_t(x - x0)] / kRows; a > .002) Blend(x, y, c, std::min(1., a));
        }
    }
    void Poly(const Shape& s, Ink c) { Fill({s}, c); }
    static Shape Leaning(double x, double y, double w, double h, double lean = kLean) { // around its middle
        const double d = lean * h / 2;
        return {{x + d, y}, {x + w + d, y}, {x + w - d, y + h}, {x - d, y + h}};
    }
    void Box(double x, double y, double w, double h, Ink c) { Poly({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}, c); }
    void Slab(double x, double y, double w, double h, Ink c, double lean = kLean) { Poly(Leaning(x, y, w, h, lean), c); }
    // A sticker: its fill inside a dark border, its hard shadow `away` to the right and down.
    void Plate(double x, double y, double w, double h, Ink fill, double border = 5, double away = 0, Ink shadow = kDark, double lean = kLean) {
        if (away > 0) Slab(x + away, y + away, w, h, shadow, lean);
        Slab(x, y, w, h, kDark, lean), Slab(x + border, y + border, w - 2 * border, h - 2 * border, fill, lean);
    }
    void Disc(double x, double y, double r, Ink c) {
        Shape s;
        for (int i = 0; i < 72; i++) s.push_back({x + r * std::cos(i * .0872664626), y + r * std::sin(i * .0872664626)});
        Poly(s, c);
    }
    void Line(Point a, Point b, double width, Ink c) {
        const double dx = b.x - a.x, dy = b.y - a.y, k = width / 2 / std::max(1e-9, std::hypot(dx, dy)), nx = -dy * k, ny = dx * k;
        Poly({{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}}, c);
    }
    void Ring(double x, double y, double r, double width, double from, double to, Ink c) { // degrees, 0 = up, clockwise
        Shape s;
        const int n = std::max(2, int((to - from) / 5));
        const auto at = [&](double rr, int i) { const double a = (from + (to - from) * i / n) * .01745329252; return Point{x + rr * std::sin(a), y - rr * std::cos(a)}; };
        for (int i = 0; i <= n; i++) s.push_back(at(r + width / 2, i));
        for (int i = n; i >= 0; i--) s.push_back(at(r - width / 2, i));
        Poly(s, c);
    }
    void Sign(Icon icon, double x, double y, double size, Ink c, double lean = 0) { // around its middle
        std::vector<Shape> shapes(1);
        for (int i = kIconFirst[int(icon)]; i < kIconFirst[int(icon) + 1]; i++) {
            const double u = (kIconPoints[i * 2] / 2400. - .5) * size, v = ((kIconPoints[i * 2 + 1] >> 1) / 2400. - .5) * size;
            shapes.back().push_back({x + u - v * lean, y + v});
            if (kIconPoints[i * 2 + 1] & 1) shapes.emplace_back();
        }
        Fill(shapes, c, true);
    }
    void Triangle(double x, double y, double size, int to, Ink c) { Poly({{x - to * size * .45, y - size / 2}, {x + to * size * .55, y}, {x - to * size * .45, y + size / 2}}, c); }

    // The ground of a page: white with grey dots, `top` and the like in units.
    void Dots(double x, double y, double w, double h) {
        Box(x, y, w, h, kWhite);
        for (double v = y + 9; v < y + h; v += 18) for (double u = x + 9; u < x + w; u += 18) Box(u - 1.5, v - 1.5, 3, 3, kDots);
    }
    // The three swooshes, drawn for a whole screen and stretched to the box.
    void Swoosh(double x, double y, double w, double h) {
        const auto shape = [&](std::initializer_list<Point> p, Ink c) {
            Shape s;
            for (const Point& q : p) s.push_back({x + q.x / 1920 * w, y + q.y / 1080 * h});
            Poly(s, c);
        };
        shape({{0, 820}, {560, 560}, {470, 690}, {1130, 430}, {1010, 590}, {1920, 250}, {1920, 470}, {900, 800}, {1010, 680}, {330, 900}, {440, 790}, {0, 960}}, kTeal);
        shape({{0, 930}, {470, 760}, {380, 870}, {1060, 640}, {930, 790}, {1920, 440}, {1920, 640}, {830, 940}, {950, 830}, {280, 1020}, {390, 920}, {0, 1040}}, kViolet);
        shape({{0, 1010}, {420, 890}, {330, 990}, {1000, 790}, {860, 930}, {1920, 610}, {1920, 1080}, {0, 1080}}, kBlue);
    }

    // ---- letters. `size` is that of CSS: a capital is .686 of it. `y` is the line they stand on.
    static std::vector<uint16_t> Codes(std::string_view s) {
        std::vector<uint16_t> out;
        for (size_t i = 0; i < s.size(); i++) {
            uint32_t v = uint8_t(s[i]);
            if (v >= 0xE0 && i + 2 < s.size()) v = (v & 15) << 12 | (uint8_t(s[i + 1]) & 63u) << 6 | (uint8_t(s[i + 2]) & 63u), i += 2;
            else if (v >= 0xC0 && i + 1 < s.size()) v = (v & 31) << 6 | (uint8_t(s[++i]) & 63u);
            out.push_back(uint16_t(v));
        }
        return out;
    }
    static const font::Glyph& Find(const font::Face& f, uint16_t code) {
        const auto* end = f.glyphs + f.count;
        const auto* g = std::lower_bound(f.glyphs, end, code, [](const font::Glyph& a, uint16_t c) { return a.code < c; });
        return g != end && g->code == code ? *g : code == '?' ? *f.glyphs : Find(f, '?');
    }
    static int Kerned(const font::Face& f, uint16_t a, uint16_t b) {
        const auto* end = f.kerns + f.kernCount;
        const uint32_t key = uint32_t(a) << 16 | b;
        const auto* k = std::lower_bound(f.kerns, end, key, [](const font::Kern& x, uint32_t v) { return (uint32_t(x.a) << 16 | x.b) < v; });
        return k != end && k->a == a && k->b == b ? k->by : 0;
    }
    static double Tight(const font::Face& f) { return &f == &font::kTitle ? -30 : 0; }
    // `steady`: every figure as wide as the widest, for columns of times.
    static double Width(const font::Face& f, double size, std::string_view s, bool steady = false) {
        double w = 0;
        Each(f, gt2::lang::Tr(s), steady, [&](const font::Glyph&, double, double to) { w = to; });
        return w * size / 1000;
    }
    double Text(const font::Face& f, double size, double x, double y, std::string_view s, Ink c, int align = 0, double lean = 0, bool steady = false) { // 0 left, 1 centre, 2 right
        s = gt2::lang::Tr(s);
        const double k = size / 1000, w = Width(f, size, s, steady);
        x -= w * align / 2;
        std::vector<Shape> shapes;
        Each(f, s, steady, [&](const font::Glyph& g, double at, double) {
            shapes.clear();
            Shape now;
            struct P { double x, y; bool on; };
            std::vector<P> raw;
            for (int i = 0; i < g.count; i++) {
                const int16_t* p = f.points + (g.first + i) * 2;
                const double up = (p[1] >> 1) * k;
                raw.push_back({x + (at + (p[0] >> 1)) * k + up * lean, y - up, (p[0] & 1) != 0});
                if (!(p[1] & 1)) continue;
                const size_t n = raw.size();
                now.clear();
                const auto on = [&](size_t j) { // the point of the curve before the control point j
                    const P &a = raw[(j + n - 1) % n], &b = raw[j];
                    return a.on ? Point{a.x, a.y} : Point{(a.x + b.x) / 2, (a.y + b.y) / 2};
                };
                for (size_t j = 0; j < n; j++) {
                    if (raw[j].on) { now.push_back({raw[j].x, raw[j].y}); continue; }
                    const Point a = on(j), m{raw[j].x, raw[j].y};
                    const P& next = raw[(j + 1) % n];
                    const Point b = next.on ? Point{next.x, next.y} : Point{(m.x + next.x) / 2, (m.y + next.y) / 2};
                    const int steps = size * unit > 60 ? 7 : 4;
                    for (int t = 1; t <= steps; t++) {
                        const double v = double(t) / steps, u = 1 - v;
                        now.push_back({u * u * a.x + 2 * u * v * m.x + v * v * b.x, u * u * a.y + 2 * u * v * m.y + v * v * b.y});
                    }
                }
                shapes.push_back(now), raw.clear();
            }
            Fill(shapes, c);
        });
        return w;
    }
    static std::string Fitted(const font::Face& f, double size, std::string_view text, double room) { // cut at the end, whole letters
        std::string s(gt2::lang::Tr(text));
        if (Width(f, size, s) <= room || (gt2::BriefGearbox(s) && Width(f, size, s) <= room)) return s;
        while (!s.empty() && Width(f, size, s + "...") > room) {
            while (s.size() > 1 && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();
            s.pop_back();
        }
        while (!s.empty() && s.back() == ' ') s.pop_back();
        return s + "...";
    }
    // The size at which the text fits, not below `least`.
    static double Size(const font::Face& f, double size, std::string_view text, double room, double least) { return std::clamp(size * room / std::max(1., Width(f, size, text)), least, size); }
    static std::vector<std::string> Lines(const font::Face& f, double size, std::string_view text, double width, double first = 0) { // the first line begins that much further right
        text = gt2::lang::Tr(text);
        std::vector<std::string> out;
        std::string line, word;
        const auto put = [&] {
            if (word.empty()) return;
            if (Width(f, size, line.empty() ? word : line + " " + word) > width - (out.empty() ? first : 0) && (!line.empty() || (first > 0 && out.empty()))) out.push_back(std::exchange(line, ""));
            line += (line.empty() ? "" : " ") + std::exchange(word, "");
        };
        for (const char ch : text) if (ch == ' ') put(); else word += ch;
        put();
        if (!line.empty()) out.push_back(line);
        return out;
    }

private:
    struct Side { double x0, y0, x1, y1; int way; };
    std::vector<Side> edges_;
    template <class F> static void Each(const font::Face& f, std::string_view s, bool steady, F&& put) {
        double at = 0;
        uint16_t before = 0;
        int wide = 0;
        if (steady) for (uint16_t d = '0'; d <= '9'; d++) wide = std::max(wide, int(Find(f, d).advance));
        for (const uint16_t code : Codes(s)) {
            const auto& g = Find(f, code);
            const bool figure = steady && code >= '0' && code <= '9';
            if (before && !steady) at += Kerned(f, before, code) + Tight(f);
            const double step = figure ? wide : g.advance;
            put(g, at + (step - g.advance) / 2, at + step), at += step, before = code;
        }
    }
};
} // namespace gt2game::rally
