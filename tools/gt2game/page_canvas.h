#pragma once
// The drawing board of our own full-screen pages (the dyno, the parts shop): 1280 x 720, their colours and their text.
#include "gt2formats/units.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "dyno_font.h"
#include "gt2formats/name_fit.h"
#include "gt2formats/translate.h"
#include "gt2formats/ui_colours.h"
#include "polish_letters.h"

namespace gt2game {
namespace page {
namespace font = dyno_font;

// What the player used last (GameWindow keeps it), for the hints that name a button of it.
enum class Controls { kKeyboard, kXbox, kSony, kOther };
inline Controls controls = Controls::kKeyboard;
inline bool sonyPad = false; // whose symbols the button hints show (GameWindow keeps it at the pad in use)

constexpr uint32_t Rgb(int r, int g, int b) { return uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16 | 0xFF000000u; }
constexpr uint32_t Raw(int v) { return Rgb(v, v, v); } // a grey as it is: of drawings and photographs
// A grey of the pages. They were written for a dark ground and now stand on a light one, so what was dark is light and the other way
// round: 0 the ground, 46 a field, 62 a line, 158 a quiet word, from 220 on the ink.
constexpr uint32_t Grey(int v) {
    constexpr int from[] = {0, 30, 50, 62, 100, 130, 158, 190, 220, 255};
    constexpr int to[][3] = {{238, 241, 246}, {252, 252, 253}, {255, 255, 255}, {203, 211, 225}, {166, 177, 196}, {112, 122, 141}, {82, 91, 109}, {46, 53, 68}, {17, 20, 28}, {17, 20, 28}};
    int i = 0;
    while (i < 8 && v > from[i + 1]) i++;
    const auto at = [&](int k) { return to[i][k] + (to[i + 1][k] - to[i][k]) * (v - from[i]) / (from[i + 1] - from[i]); };
    return Rgb(at(0), at(1), at(2));
}
// The colours of the rally stickers (rally_board.h): black and white plates on a light ground, blue signs, a red tag, yellow under what
// is chosen, violet for the second line of a graph. kWhite is for words on blue, red and the dark foot.
constexpr uint32_t kBack = Rgb(238, 241, 246), kPanel = Grey(46), kCell = Rgb(255, 222, 110), kLine = Grey(62), kText = Rgb(17, 20, 28), kDim = Grey(158), kWhite = Rgb(255, 255, 255),
                   kMain = Rgb(20, 89, 230), kMainDark = Rgb(17, 20, 28), kMainDeep = Rgb(214, 226, 252),
                   kTag = Rgb(236, 42, 48), kSteel = Rgb(91, 53, 201), kGood = Rgb(8, 132, 72), kWarn = Rgb(190, 98, 0), kBad = Rgb(214, 24, 34),
                   kTeal = Rgb(18, 181, 176), kCoin = Rgb(255, 197, 31);

inline uint32_t Mix(uint32_t a, uint32_t b, double t) {
    const int w = int(std::clamp(t, 0.0, 1.0) * 256);
    uint32_t out = 0xFF000000u;
    for (int s = 0; s < 24; s += 8) out |= uint32_t((int(a >> s & 255) * (256 - w) + int(b >> s & 255) * w) >> 8) << s;
    return out;
}

struct Canvas {
    static constexpr int W = 1280, H = 720;
    std::vector<uint32_t> px = std::vector<uint32_t>(size_t(W) * H, kBack);
    int money = -1;            // the credits the foot shows
    int cursor[2] = {-1, -1};  // where the arrow points, drawn last
    enum class Ground { kLight, kDark } ground = Ground::kLight; // under the button hints
    void Blend(int x, int y, uint32_t c, double a) {
        if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
        uint32_t& d = px[size_t(y) * W + size_t(x)];
        d = a >= 1 ? c : Mix(d, c, a);
    }
    void Box(int x, int y, int w, int h, uint32_t c) {
        for (int j = std::max(0, y); j < std::min(H, y + h); j++) std::fill_n(px.begin() + ptrdiff_t(j) * W + std::max(0, x), std::min(W, x + w) - std::max(0, x), c);
    }
    void Frame(int x, int y, int w, int h, uint32_t c, int t = 2) { Box(x, y, w, t, c), Box(x, y + h - t, w, t, c), Box(x, y, t, h, c), Box(x + w - t, y, t, h, c); }
    void Line(double x0, double y0, double x1, double y1, uint32_t c, double width, bool dashed = false) {
        const double dx = x1 - x0, dy = y1 - y0, length = std::hypot(dx, dy), r = width / 2;
        if (length < 1e-6) return;
        for (int y = int(std::min(y0, y1) - r - 1); y <= int(std::max(y0, y1) + r + 1); y++)
            for (int x = int(std::min(x0, x1) - r - 1); x <= int(std::max(x0, x1) + r + 1); x++) {
                if (dashed && x % 12 >= 7) continue;
                const double u = std::clamp(((x - x0) * dx + (y - y0) * dy) / (length * length), 0.0, 1.0);
                Blend(x, y, c, std::clamp(r + .5 - std::hypot(x - x0 - u * dx, y - y0 - u * dy), 0.0, 1.0));
            }
    }
    // A ring from r0 to r1 between two angles (degrees, 0 = up, clockwise).
    void Arc(double cx, double cy, double r0, double r1, double from, double to, uint32_t c) {
        for (int y = int(cy - r1 - 1); y <= int(cy + r1 + 1); y++)
            for (int x = int(cx - r1 - 1); x <= int(cx + r1 + 1); x++) {
                const double d = std::hypot(x - cx, y - cy);
                if (d < r0 - 1 || d > r1 + 1) continue;
                const double a = std::atan2(x - cx, cy - y) * 57.29578;
                if (a >= from && a <= to) Blend(x, y, c, std::clamp(d - r0 + .5, 0.0, 1.0) * std::clamp(r1 + .5 - d, 0.0, 1.0));
            }
    }
    // The font that holds a letter: the page's own, or its Polish letters, which stand some rows higher.
    static const font::Font& Holds(const font::Font& f, char16_t code) {
        if (code < 0xD3 || (code > 0xD3 && code < 0xF3)) return f;
        return &f == &font::kSmall ? font::kSmallPolish : &f == &font::kMedium ? font::kMediumPolish : font::kLargePolish;
    }
    static const font::Glyph* Find(const font::Font& page, char16_t code) {
        const font::Font& f = Holds(page, code);
        for (int i = 0; i < f.count; i++) if (f.glyphs[i].code == code) return &f.glyphs[i];
        return code == u'?' ? nullptr : Find(page, u'?');
    }
    // Rounded shapes: `t` = 0 filled, else a line of that width along the inside of the edge.
    void Round(int x, int y, int w, int h, double r, uint32_t c, double t = 0) {
        r = std::min({r, w / 2.0, h / 2.0});
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                if (t > 0 && i > r + t && i < w - r - t && j > t + 1 && j < h - t - 1) continue;
                const double dx = std::max({r - (i + .5), i + .5 - (w - r), 0.0}), dy = std::max({r - (j + .5), j + .5 - (h - r), 0.0});
                const double inside = dx > 0 && dy > 0 ? r - std::hypot(dx, dy) : std::min({i + .5, j + .5, w - i - .5, h - j - .5});
                double a = std::clamp(inside + .5, 0.0, 1.0);
                if (t > 0) a *= std::clamp(t + .5 - inside, 0.0, 1.0);
                Blend(x + i, y + j, c, a);
            }
    }
    // A leaning plate of the stickers; x, y is where it would stand upright.
    void Slab(int x, int y, int w, int h, uint32_t c, double lean = .176) {
        for (int j = 0; j < h; j++) {
            const double left = x + (h / 2.0 - j - .5) * lean;
            for (int i = int(std::floor(left)); i <= int(left) + w + 1; i++) Blend(i, y + j, c, std::clamp(std::min(i + 1 - left, left + w - i), 0.0, 1.0));
        }
    }
    void Plate(int x, int y, int w, int h, uint32_t fill, int border = 3, int away = 4, double lean = .176) { // with its hard shadow
        if (away) Slab(x + away, y + away, w, h, kText, lean);
        Slab(x, y, w, h, kText, lean), Slab(x + border, y + border, w - 2 * border, h - 2 * border, fill, lean);
    }
    void Picture(const font::Picture& p, int x, int y, uint32_t c) {
        for (int j = 0; j < p.height; j++)
            for (int i = 0; i < p.width; i++) Blend(x + i, y + j, c, p.coverage[j * p.width + i] / 255.0);
    }
    template <class F> static void Each(std::string_view s, F&& f) { // UTF-8, one- and two-byte forms
        for (size_t i = 0; i < s.size(); i++) {
            uint32_t v = uint8_t(s[i]);
            if (v >= 0xC0 && i + 1 < s.size()) v = (v & 31) << 6 | (uint8_t(s[++i]) & 63);
            f(char16_t(v));
        }
    }
    static int Width(const font::Font& f, std::string_view s) {
        s = gt2::lang::Tr(s);
        int w = 0;
        size_t at = 0;
        while (at < s.size()) {
            const size_t open = s.find('{', at), close = open == s.npos ? s.npos : s.find('}', open);
            Each(s.substr(at, close == s.npos ? s.npos : open - at), [&](char16_t c) { w += Find(f, c)->advance; });
            if (close == s.npos) break;
            w += ButtonWidth(f, s.substr(open + 1, close - open - 1)), at = close + 1;
        }
        return w;
    }
    void Text(const font::Font& f, int x, int y, std::string_view s, uint32_t c, int align = 0) { // align 0 left, 1 centre, 2 right
        s = gt2::lang::Tr(s);
        if (align) x -= Width(f, s) / (align == 1 ? 2 : 1);
        size_t at = 0;
        while (at < s.size()) { // {A} and the like are the pad's buttons
            const size_t open = s.find('{', at), close = open == s.npos ? s.npos : s.find('}', open);
            x = Plain(f, x, y, s.substr(at, close == s.npos ? s.npos : open - at), c);
            if (close == s.npos) break;
            const std::string_view name = s.substr(open + 1, close - open - 1);
            Button(f, x, y, name), x += ButtonWidth(f, name), at = close + 1;
        }
    }
    int Plain(const font::Font& f, int x, int y, std::string_view s, uint32_t c) {
        return Letters(f, x, y, s, c);
    }
    int Letters(const font::Font& page, int x, int y, std::string_view s, uint32_t c) {
        Each(s, [&](char16_t code) {
            const auto& g = *Find(page, code);
            const font::Font& f = g.code == code ? Holds(page, code) : page;
            const int top = y + page.height - f.height;
            for (int j = 0; j < f.height; j++)
                for (int i = 0; i < g.width; i++) Blend(x + g.left + i, top + j, c, f.coverage[g.offset + uint32_t(j * g.width + i)] / 255.0);
            x += g.advance;
        });
        return x;
    }
    // ---- the pad's buttons, named after an Xbox pad: A B X Y, LB RB LT RT, View, U (up / down), S (left / right), D (d-pad)
    static std::string_view Label(std::string_view name) {
        if (!sonyPad) return name == "R3" ? "RS" : name == "View" ? "VIEW" : name == "Start" ? "MENU" : name;
        return name == "LB" ? "L1" : name == "RB" ? "R1" : name == "LT" ? "L2" : name == "RT" ? "R2" : name == "View" ? "SHARE" : name == "Start" ? "OPTIONS" : name;
    }
    static bool Letter(std::string_view name) { return name == "A" || name == "B" || name == "X" || name == "Y"; }
    static bool Arrows(std::string_view name) { return name == "U" || name == "S" || name == "D"; }
    static int ButtonWidth(const font::Font& f, std::string_view name) {
        const int size = f.height * 9 / 10;
        return Letter(name) || Arrows(name) ? size + 6 : Width(f, Label(name)) + 18;
    }
    void Button(const font::Font& f, int x, int y, std::string_view name) {
        const double size = f.height * .9, r = size / 2 - 1, cx = x + size / 2, cy = y + f.height * .5;
        const uint32_t ink = kWhite, rim = ground == Ground::kDark ? kWhite : kText;
        if (Arrows(name)) {
            const double a = r * .32, b = r * .95;
            const auto arrow = [&](double dx, double dy) {
                for (double t = 0; t <= 1; t += .08) { // a filled triangle
                    const double at = a + (b - a) * t, half = (b - a) * (1 - t) * .9;
                    Line(cx + dx * at - dy * half, cy + dy * at - dx * half, cx + dx * at + dy * half, cy + dy * at + dx * half, rim, 1.4);
                }
            };
            if (name != "S") arrow(0, -1), arrow(0, 1);
            if (name != "U") arrow(-1, 0), arrow(1, 0);
            return;
        }
        if (!Letter(name)) {
            const int w = ButtonWidth(f, name) - 6, h = f.height * 8 / 10, top = int(y + f.height * .47) - h / 2;
            Box(x + 2, top, w - 4, h, rim), Box(x, top + 2, w, h - 4, rim), Box(x + 2, top + 2, w - 4, h - 4, Rgb(50, 56, 70));
            Plain(f, x + 6, y, Label(name), ink);
            return;
        }
        if (!sonyPad) {
            const uint32_t c = name == "A" ? Rgb(96, 190, 70) : name == "B" ? Rgb(222, 62, 52) : name == "X" ? Rgb(48, 132, 220) : Rgb(236, 186, 30);
            Arc(cx, cy, 0, r, -180, 180, c);
            Plain(f, int(std::lround(cx - Width(f, name) / 2.0)), y, name, name == "Y" ? kText : kWhite);
            return;
        }
        Arc(cx, cy, 0, r, -180, 180, Rgb(50, 56, 70)), Arc(cx, cy, r - 1.2, r, -180, 180, rim);
        const double k = r * .52;
        if (name == "A") Line(cx - k, cy - k, cx + k, cy + k, Rgb(124, 178, 232), 2.4), Line(cx - k, cy + k, cx + k, cy - k, Rgb(124, 178, 232), 2.4);
        else if (name == "B") Arc(cx, cy, k * .95, k * 1.25, -180, 180, Rgb(240, 110, 100));
        else if (name == "X") {
            const uint32_t c = Rgb(236, 150, 200);
            Line(cx - k, cy - k, cx + k, cy - k, c, 2), Line(cx + k, cy - k, cx + k, cy + k, c, 2), Line(cx + k, cy + k, cx - k, cy + k, c, 2), Line(cx - k, cy + k, cx - k, cy - k, c, 2);
        } else {
            const uint32_t c = Rgb(110, 214, 180);
            const double top = cy - k * 1.2, low = cy + k * .75, side = k * 1.15;
            Line(cx, top, cx + side, low, c, 2), Line(cx + side, low, cx - side, low, c, 2), Line(cx - side, low, cx, top, c, 2);
        }
    }
};

template <class... A> std::string Format(const char* f, A... a) {
    char buffer[200];
    std::snprintf(buffer, sizeof buffer, f, a...);
    return buffer;
}
inline std::string Thousands(int v) {
    std::string s = std::to_string(v);
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return s;
}

inline std::string Capitals(std::string_view s) {
    std::string out(s);
    for (char& ch : out) if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
    return out;
}

// The menus' arrow, its tip at x, y.
inline void Cursor(Canvas& c, int x, int y) {
    static constexpr double shape[][2] = {{0, 0}, {5, 25}, {11, 19}, {20, 32}, {27, 27}, {18, 15}, {26, 11}};
    constexpr int n = int(std::size(shape));
    const auto fill = [&](double ox, double oy, uint32_t colour) {
        for (int j = -2; j < 36; j++)
            for (int i = -2; i < 32; i++) {
                int hits = 0;
                for (int s = 0; s < 4; s++) {
                    const double px = i + .25 + s % 2 * .5, py = j + .25 + s / 2 * .5;
                    bool in = false;
                    for (int a = 0, b = n - 1; a < n; b = a++)
                        if ((shape[a][1] > py) != (shape[b][1] > py) && px < (shape[b][0] - shape[a][0]) * (py - shape[a][1]) / (shape[b][1] - shape[a][1]) + shape[a][0]) in = !in;
                    hits += in;
                }
                c.Blend(int(x + i + ox), int(y + j + oy), colour, hits / 4.0);
            }
    };
    fill(3, 4, kText);
    for (int d = 0; d < 4; d++) fill(d % 2 * 2 - 1, d / 2 * 2 - 1, Rgb(20, 24, 36));
    fill(0, 0, Rgb(250, 250, 252));
}

// One bar of a list; the chosen one is yellow and framed.
inline void Row(Canvas& c, int x, int y, int w, int h, bool on, bool wide = true) {
    if (on) c.Box(x + 3, y + 3, w, h, kText);
    c.Box(x, y, w, h, on ? kCell : kPanel);
    if (on) c.Frame(x, y, w, h, kText, 2);
    if (on && wide) c.cursor[0] = x + w - 8, c.cursor[1] = y + h / 2;
}
// A field for figures and text: a white plate with a dark border and a hard shadow, blue around what is chosen.
inline void Panel(Canvas& c, int x, int y, int w, int h, bool lit = false) {
    c.Round(x + 5, y + 5, w, h, 9, kText), c.Round(x, y, w, h, 9, kText), c.Round(x + 3, y + 3, w - 6, h - 6, 6, Grey(50));
    if (lit) c.Round(x + 3, y + 3, w - 6, h - 6, 6, kMain, 4);
}

// A button of the shops: a leaning plate around the word, blue when chosen.
inline void Pill(Canvas& c, int x, int y, int w, int h, std::string_view text, bool on, bool off = false, bool due = false) { // due: waits to be pressed, blue word and frame
    c.Plate(x, y, w, h, on ? kMain : Grey(50), 3, on ? 5 : 0);
    if (due && !on) c.Slab(x, y, w, h, kMain), c.Slab(x + 4, y + 4, w - 8, h - 8, Grey(50));
    c.Text(font::kSmall, x + w / 2, y + (h - font::kSmall.height) / 2, text, off ? on ? Rgb(170, 196, 250) : Grey(110) : on ? kWhite : due ? kMain : kText, 1);
    if (on) c.cursor[0] = x + w - 26, c.cursor[1] = y + h / 2;
}

inline void Coin(Canvas& c, double cx, double cy, double r) { // the yellow coin
    c.Arc(cx, cy, 0, r, -181, 181, kText), c.Arc(cx, cy, 0, r - 2, -181, 181, kCoin);
}
inline int Money(Canvas& c, int right, int y, int money, uint32_t ink = kText) { // the coin and the credits
    const std::string s = Thousands(money);
    const int x = right - Canvas::Width(font::kMedium, s) - 48;
    Coin(c, x + 20, y + 20, 19), c.Picture(font::kCoin, x, y - 1, kText);
    c.Text(font::kMedium, right, y + 1, s, ink, 2);
    return x;
}

// A row of a menu at the left of a page: white, blue when chosen, black for the one that matters most.
inline void MenuRow(Canvas& c, const font::Font& f, int x, int y, int w, int h, std::string_view text, bool on, bool live = true, bool big = false) {
    if (on) c.Box(x + 4, y + 4, w, h, kText);
    c.Box(x, y, w, h, live ? kText : kLine), c.Box(x + 2, y + 2, w - 4, h - 4, !live ? Grey(20) : on ? kMain : big ? kText : kPanel);
    c.Box(x + 2, y + 2, 7, h - 4, !live ? kLine : on ? kCoin : big ? kTag : kMain);
    c.Text(f, x + 26, y + (h - f.height) / 2, text, !live ? Grey(110) : on || big ? kWhite : kText);
    if (on) c.cursor[0] = x + w - 34, c.cursor[1] = y + h / 2 - 4;
}
// A white field with its name on a leaning blue sign.
inline void NamedField(Canvas& c, int x, int y, int w, int h, std::string_view name, uint32_t colour = kMain) {
    c.Round(x, y, w, h, 9, kText), c.Round(x + 2, y + 2, w - 4, h - 4, 7, kPanel);
    c.Slab(x + 12, y + 8, Canvas::Width(font::kSmall, name) + 24, 28, colour), c.Text(font::kSmall, x + 24, y + 9, name, kWhite);
}

// The head of a page: its name over the stripes, and the tags of where we are at the right edge.
// `photo`: a picture is behind it, so the name gets a plate. `keep`: pixels after the title that the car's name leaves to something else. Returns where the name starts.
inline int Header(Canvas& c, std::string_view title, std::string_view sub, int money, bool photo = false, int keep = 0) {
    int left = Canvas::W;
    c.money = money;
    const int w = std::max(200, Canvas::Width(font::kLarge, title) + 40);
    if (!photo) // wide pale stripes across the empty ground
        for (int y = 64; y < 661; y++)
            for (const auto& [at, wide, colour, strength] : {std::tuple{1130, 96, kTeal, .13}, {1236, 60, kSteel, .11}, {1306, 30, kTag, .10}}) {
                const int from = at + (360 - y) * 3 / 5;
                for (int i = std::max(0, from); i < std::min(Canvas::W, from + wide); i++)
                    if (uint32_t& p = c.px[size_t(y) * Canvas::W + size_t(i)]; p == kBack) p = Mix(p, colour, strength);
            }
    if (photo) c.Plate(-20, 4, 20 + w + 34, 46, Grey(50), 3, 0);
    c.Text(font::kLarge, 40, 4, title, kText);
    c.Slab(-20, 52, 40 + w, 6, kTeal), c.Slab(-20, 58, 20 + w, 5, kSteel);
    const std::string name = Capitals(title);
    const int red = Canvas::W - Canvas::Width(font::kSmall, name) - 76;
    if (!sub.empty()) {
        const auto fits = [&](const std::string& s) { return red - Canvas::Width(font::kSmall, s) - 40 >= 40 + w + 8 + keep; };
        std::string fitted(sub); // a long car name stays off the page's own
        if (!fits(fitted)) fitted = gt2::ShortName(fitted, fits), sub = fitted;
        const int x = left = red - Canvas::Width(font::kSmall, sub) - 40;
        c.Plate(x, 14, red - x + 12, 34, Grey(50), 3, 4), c.Text(font::kSmall, x + 20, 18, sub, kText);
    }
    c.Plate(red, 14, 400, 34, kTag, 3, 4), c.Text(font::kSmall, red + 22, 18, name, kWhite);
    return std::min(left, red);
}

// The dyno's top row: title, credits, the tutorial's buttons, the car. Nothing lies on anything else, however long the name and in every language.
struct TopRow { int money, moneyEnd, hint, hintEnd, name; };
inline TopRow DynoHeader(Canvas& c, std::string_view name, int money, std::string_view hint = {}) {
    const int coins = Canvas::Width(font::kMedium, Thousands(money)) + 48, words = hint.empty() ? 0 : Canvas::Width(font::kSmall, hint) + 24;
    const int left = Header(c, "Dyno", name, money, false, coins + words + 24);
    const int hintEnd = std::min(900, left - 20), moneyEnd = std::min(560, hint.empty() ? left - 20 : hintEnd - words);
    Money(c, moneyEnd, 12, money);
    if (!hint.empty()) c.Text(font::kSmall, hintEnd, 18, hint, kText, 2);
    return {moneyEnd - coins, moneyEnd, hintEnd - words + 24, hintEnd, left};
}

// The bar at the foot: the way out, what the buttons do, the credits.
inline void Footer(Canvas& c, std::string hints) {
    constexpr int kHints = 40;
    const int room = (c.money >= 0 ? 1156 - Canvas::Width(font::kMedium, Thousands(c.money)) - 48 : Canvas::W - 40) - kHints - 16;
    for (int gap = 5; gap > 2 && Canvas::Width(font::kSmall, hints) > room; gap--) // closer together when the credits need the room
        for (size_t at = 0; (at = hints.find(std::string(size_t(gap), ' '), at)) != hints.npos; at += size_t(gap) - 1) hints.erase(at, 1);
    for (const char* known : {"{U}", "{S}", "{LT}", "{LB}"}) { // still too long: without what everybody knows
        const size_t at = hints.find(known), next = at == hints.npos ? at : hints.find("  {", at);
        if (next != hints.npos && Canvas::Width(font::kSmall, hints) > room) hints.erase(at, next + 2 - at);
    }
    c.Box(0, 665, Canvas::W, 55, kText), c.Box(0, 661, Canvas::W, 3, kTeal), c.Box(0, 664, Canvas::W, 3, kSteel);
    c.ground = Canvas::Ground::kDark, c.Text(font::kSmall, kHints, 680, hints, kWhite), c.ground = Canvas::Ground::kLight;
    if (c.money >= 0) {
        c.Slab(1174, 672, 130, 42, kMain), c.Picture(font::kCar, 1188, 677, kWhite);
        Money(c, 1156, 672, c.money, kWhite);
    }
    if (c.cursor[0] >= 0) Cursor(c, c.cursor[0], c.cursor[1]);
}

// The price over its line and the plate of the button, right edge at `right`.
inline void Buy(Canvas& c, int x, int right, int y, std::string_view price, uint32_t colour, std::string_view word = "BUY") {
    const int w = std::max(76, Canvas::Width(font::kMedium, word) + 32), left = right - w;
    c.Box(x, y + 20, left - x + 12, 4, kText), c.Plate(left, y - 24, w, 48, kTag, 3, 5);
    c.Text(font::kMedium, left + w / 2, y - 18, word, kWhite, 1);
    Coin(c, x + 15, y, 14), c.Text(font::kSmall, x + 15, y - 13, "$", kText, 1);
    c.Text(font::kMedium, left - 16, y - 19, price, colour, 2);
}

} // namespace page
} // namespace gt2game
