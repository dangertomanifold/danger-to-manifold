#pragma once
// The words and figures of the race HUD in our own lettering: stickers on a rally car, heavy leaning letters on white plates with a dark
// border and a hard coloured shadow. Painted once into an atlas at the size they have on this very screen, so they are sharp at every resolution.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "gt2formats/translate.h"
#include "gt2view/race_gauges.h"
#include "gt2view/race_word_font.h"
#include "gt2view/see_through.h"

namespace gt2view {

constexpr int kWordAtlasW = 1536, kWordAtlasH = 1024; // texels

class RaceWords {
public:
    using Rgb = std::array<uint8_t, 3>;
    enum Size { kName, kFigure, kMessage, kTyre, kPlace, kHuge, kSizes };
    enum Edge { kLeft, kCentre, kRight }; // of a wide screen
    struct Quad : GaugeQuad { Edge edge = kLeft; };
    static constexpr double kCap[kSizes] = {4.2, 5.7, 7.4, 4.7, 14.6, 32}; // the height of a capital in the HUD's 320 x 240 layout
    static constexpr double kRim[kSizes] = {0, 0, 0, .9, 0, 2.1};          // the dark edge of the letters that stand on no plate
    static constexpr double kLean = .176; // of the letters and of the plates
    static constexpr Rgb kDark{17, 20, 28}, kWhite{255, 255, 255}, kGrey{91, 99, 114}, kRed{236, 42, 48}, kBlue{20, 89, 230}, kTeal{18, 181, 176}, kViolet{91, 53, 201},
        kGreen{23, 163, 74}, kYellow{255, 197, 31}, kPale{215, 221, 231}, kGold{245, 184, 30}, kSilver{178, 187, 201}, kBronze{205, 120, 52};

    // `pixels`: of the screen for one unit of the layout. True when the atlas was painted anew and has to go to the card.
    bool Fit(double pixels) {
        if (pixels <= 0) pixels = 4.5;
        if (std::abs(pixels - pixels_) < 1e-6) return false;
        pixels_ = pixels;
        std::array<double, kSizes> scales{};
        for (int s = 0; s < kSizes; s++) scales[size_t(s)] = std::min(pixels, FontOf(s).cap / kCap[s]);
        while (!Paint(scales)) { // the largest give way first
            if (scales[kHuge] > pixels * .45) scales[kHuge] *= .94;
            else for (double& k : scales) k *= .94;
        }
        return true;
    }
    const std::vector<uint32_t>& Atlas() const { return px_; }

    void Clear() { quads.clear(); }
    std::vector<Quad> quads;
    Edge edge = kLeft;
    double open = 1, openAt = 0; // a message that closes: what is left of its height around `openAt`

    static std::u32string Decode(std::string_view s) {
        std::u32string out;
        for (size_t i = 0; i < s.size();) {
            const uint8_t c = uint8_t(s[i++]);
            if ((c == 0xC2 || c == 0xC3 || c == 0xC4 || c == 0xC5) && i < s.size() && (uint8_t(s[i]) & 0xC0) == 0x80) out += char32_t((c & 31) << 6 | (uint8_t(s[i++]) & 63));
            else out += char32_t(c);
        }
        return out;
    }
    static std::string Said(std::string_view english) {
        if (gt2::lang::Current() == gt2::lang::Language::kEnglish) return std::string(english);
        return std::string(gt2::lang::TrAs("hud:", english));
    }
    double Width(Size size, std::string_view text, bool steady = false) const { return Lay(size, Decode(text), steady, nullptr); }
    // `y`: the line the letters stand on. `align`: 0 = from x, 1 = around it, 2 = up to it. `steady`: every digit as wide as the next, for what counts.
    double Text(Size size, double x, double y, std::string_view text, Rgb ink, int align = 0, bool steady = false) {
        const std::u32string s = Decode(text);
        const double w = Lay(size, s, steady, nullptr);
        pen_ = SnapX(x - w * align / 2), line_ = SnapY(y);
        if (kRim[size] > 0) ink_ = kDark, rim_ = true, Lay(size, s, steady, this); // all the rims below all the letters
        ink_ = ink, rim_ = false, Lay(size, s, steady, this);
        return w;
    }
    // The same with its rim once more behind it, as a hard shadow.
    double Shadowed(Size size, double x, double y, std::string_view text, Rgb ink, Rgb shadow, double away, int align = 0) {
        const std::u32string s = Decode(text);
        pen_ = SnapX(x - Lay(size, s, false, nullptr) * align / 2 + away), line_ = SnapY(y + away), ink_ = shadow, rim_ = true;
        Lay(size, s, false, this);
        return Text(size, x, y, text, ink, align);
    }
    // A box that leans like the letters; `x` and `w` are those of its middle. The leaning edges are smoothed over a pixel of the screen.
    void Slab(double x, double y, double w, double h, Rgb colour) {
        const double y0 = SnapY(y), y1 = SnapY(y + h), half = .5 / pixels_, from = through_ ? kThrough : 0;
        if (w < 2 * half) return;
        const auto part = [&](double x0, double x1, double u0, double u1) {
            Cell(x0, y0, x1, y1, from + u0, 8, from + u1, 8, colour);
            Quad& q = quads.back();
            const float lean = float(kLean * (y1 - y0) / 2);
            q.x[0] += lean, q.x[1] += lean, q.x[2] -= lean, q.x[3] -= lean;
        };
        part(x - half, x + half, kEdge + .5, kEdge + 15.5), part(x + half, x + w - half, 4, 12), part(x + w - half, x + w + half, kEdge + 15.5, kEdge + .5);
    }
    void Plate(double x, double y, double w, double h, Rgb fill, Rgb shadow) {
        constexpr double away = 1.9;
        Slab(x + away * (1 - kLean), y + away, w, h, shadow), Slab(x, y, w, h, kDark);
        Slab(x + kBorder, y + kBorder, w - 2 * kBorder, h - 2 * kBorder, fill);
    }
    // The same for what only comes up for a moment: the road shows through it, so its parts stand side by side and never on each other.
    void Sheet(double x, double y, double w, double h, Rgb fill, Rgb shadow) {
        constexpr double away = 1.9, b = kBorder;
        through_ = true;
        Slab(x + away * (1 - kLean) - (h - away) / 2 * kLean, y + h, w, away, shadow), Slab(x + w - away / 2 * kLean, y + away, away, h - away, shadow);
        Slab(x + (h - b) / 2 * kLean, y, w, b, kDark), Slab(x - (h - b) / 2 * kLean, y + h - b, w, b, kDark);
        Slab(x, y + b, b, h - 2 * b, kDark), Slab(x + w - b, y + b, b, h - 2 * b, kDark);
        Slab(x + b, y + b, w - 2 * b, h - 2 * b, fill);
        through_ = false;
    }
    static constexpr double kBorder = 1.25;
    void Dot(double x, double y, double size, Rgb colour) { // with its rim
        const double r = size / 2 + .8;
        Cell(x - r, y - r, x + r, y + r, kDot, 0, kDot + kDotSize, kDotSize, kDark);
        Cell(x - size / 2, y - size / 2, x + size / 2, y + size / 2, kDot, 0, kDot + kDotSize, kDotSize, colour);
    }

private:
    static constexpr const word_font::Font& FontOf(int size) { return size >= kPlace ? word_font::kLarge : word_font::kWord; }
    static constexpr int kDot = 32, kDotSize = 48, kEdge = 96, kThrough = 128, kTop = 50; // the cells of the first rows
    struct Spot { float u = 0, v = 0, w = 0, h = 0, left = 0, top = 0; }; // texels, and the corner from the pen in the layout's units
    struct Placed { char32_t code; double advance; Spot fill, rim; };

    static bool Needed(int size, char32_t c) { // only as far as they are used
        const bool digit = c >= '0' && c <= '9';
        return size == kPlace || size == kTyre ? digit : size != kFigure || digit || c == ':' || c == '.' || c == '-' || c == '/';
    }

    double SnapX(double x) const {
        const double from = edge == kLeft ? 0 : edge == kRight ? 320 : 160;
        return from + std::round((x - from) * pixels_) / pixels_;
    }
    double SnapY(double y) const { return std::round(y * pixels_) / pixels_; }

    void Cell(double x0, double y0, double x1, double y1, double u0, double v0, double u1, double v1, Rgb colour) {
        if (open < 1) y0 = openAt + (y0 - openAt) * open, y1 = openAt + (y1 - openAt) * open;
        Quad q;
        q.x = {float(x0), float(x1), float(x1), float(x0)}, q.y = {float(y0), float(y0), float(y1), float(y1)};
        q.u = {float(u0), float(u1), float(u1), float(u0)}, q.v = {float(v0), float(v0), float(v1), float(v1)};
        q.color = colour, q.edge = edge, q.left = edge == kLeft;
        quads.push_back(q);
    }
    const Placed* Find(int size, char32_t c) const {
        for (const Placed& p : placed_[size]) if (p.code == c) return &p;
        return nullptr;
    }
    double Lay(Size size, const std::u32string& s, bool steady, RaceWords* out) const {
        const word_font::Font& font = FontOf(size);
        const double unit = kCap[size] / font.cap;
        double at = 0;
        for (const char32_t c : s) {
            if (c == ' ') { at += font.space / 16. * unit; continue; }
            const Placed* p = Find(size, c);
            if (!p) continue;
            const bool digit = steady && c >= '0' && c <= '9';
            const double step = digit ? digit_[size] : p->advance, in = digit ? (step - p->advance) / 2 : 0;
            if (out) {
                const Spot& spot = out->rim_ ? p->rim : p->fill;
                const double k = 1 / scales_[size], x = out->pen_ + std::round((at + in) * pixels_) / pixels_ + spot.left, y = out->line_ - spot.top, foot = y + spot.h * k;
                out->Cell(x, y, x + spot.w * k, foot, spot.u, spot.v, spot.u + spot.w, spot.v + spot.h, out->ink_);
            }
            at += step;
        }
        return at;
    }

    bool Paint(const std::array<double, kSizes>& scales) {
        px_.assign(size_t(kWordAtlasW) * kWordAtlasH, 0xFFFFFF), scales_ = scales; // white, no dark seam around the letters
        const auto put = [&](int x, int y, double a) { px_[size_t(y) * kWordAtlasW + size_t(x)] = uint32_t(std::lround(std::clamp(a, 0., 1.) * 255)) << 24 | 0xFFFFFFu; };
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) put(x, y, 1), put(kEdge + x, y, x / 15.), put(kThrough + x, y, kSeeThrough), put(kThrough + kEdge + x, y, x / 15. * kSeeThrough);
        for (int y = 0; y < kDotSize; y++) for (int x = 0; x < kDotSize; x++) put(kDot + x, y, (kDotSize / 2. - 2 - std::hypot(x + .5 - kDotSize / 2., y + .5 - kDotSize / 2.)) / 4);
        int atX = 0, atY = kTop, row = 0;
        const auto place = [&](int w, int h, Spot& spot) {
            if (atX + w + 2 > kWordAtlasW) atX = 0, atY += row, row = 0;
            if (atY + h + 2 > kWordAtlasH) return false;
            spot.u = float(atX + 1), spot.v = float(atY + 1), spot.w = float(w), spot.h = float(h);
            atX += w + 2, row = std::max(row, h + 2);
            return true;
        };
        std::vector<double> ink;
        for (int s = 0; s < kSizes; s++) {
            const word_font::Font& font = FontOf(s);
            const double scale = scales[size_t(s)], step = font.cap / (kCap[s] * scale), unit = kCap[s] / font.cap; // the font's texels for one of ours
            const double rim = kRim[s] * scale;
            const int reach = int(std::ceil(rim)) + 1;
            placed_[s].clear(), digit_[s] = 0;
            for (int i = 0; i < font.count; i++) {
                const word_font::Glyph& g = font.glyphs[i];
                if (!Needed(s, g.code)) continue;
                const int x0 = int(std::floor(g.left / step)), x1 = int(std::ceil((g.left + g.width) / step));
                const int y0 = int(std::floor(-g.top / step)), y1 = int(std::ceil((-g.top + g.height) / step)), w = x1 - x0, h = y1 - y0;
                Placed p{g.code, g.advance / 16. * unit, {}, {}};
                if (!place(w, h, p.fill) || (rim > 0 && !place(w + 2 * reach, h + 2 * reach, p.rim))) return false;
                p.fill.left = float(x0 / scale), p.fill.top = float(-y0 / scale), p.rim.left = float((x0 - reach) / scale), p.rim.top = float((reach - y0) / scale);
                const auto hex = [&](int x, int y) {
                    if (x < 0 || y < 0 || x >= g.width || y >= g.height) return 0;
                    const char c = font.coverage[g.offset + uint32_t(y) * g.width + uint32_t(x)];
                    return c <= '9' ? c - '0' : c - 'a' + 10;
                };
                ink.assign(size_t(w) * size_t(h), 0);
                for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { // the mean of what the texel covers
                    const double left = (x0 + x) * step - g.left, top = (y0 + y) * step + g.top;
                    double sum = 0;
                    for (int v = int(std::floor(top)); v < top + step; v++) {
                        const double down = std::min(v + 1., top + step) - std::max(double(v), top);
                        for (int u = int(std::floor(left)); u < left + step; u++) sum += hex(u, v) * down * (std::min(u + 1., left + step) - std::max(double(u), left));
                    }
                    put(int(p.fill.u) + x, int(p.fill.v) + y, ink[size_t(y) * size_t(w) + size_t(x)] = sum / (15 * step * step));
                }
                if (g.code >= '0' && g.code <= '9') digit_[s] = std::max(digit_[s], p.advance);
                placed_[s].push_back(p);
                if (rim <= 0) continue;
                // The distance to the letter, column by column and then along the rows.
                constexpr double kFar = 1e6;
                const int W = w + 2 * reach, H = h + 2 * reach;
                std::vector<double> down(size_t(W) * size_t(H), kFar);
                for (int x = 0; x < w; x++) for (int y = 0; y < H; y++) for (int v = std::max(0, y - reach - reach); v <= std::min(h - 1, y); v++)
                    if (const double a = ink[size_t(v) * size_t(w) + size_t(x)]; a > .02) {
                        const double d = std::max(0., std::abs(v + reach - y) + .5 - a);
                        double& to = down[size_t(y) * size_t(W) + size_t(x + reach)];
                        to = std::min(to, d * d);
                    }
                for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                    double near = kFar;
                    for (int u = std::max(0, x - reach); u <= std::min(W - 1, x + reach); u++) near = std::min(near, down[size_t(y) * size_t(W) + size_t(u)] + double((u - x) * (u - x)));
                                        put(int(p.rim.u) + x, int(p.rim.v) + y, rim + .5 - std::sqrt(near));
                }
            }
        }
        return true;
    }

    double pixels_ = 0, pen_ = 0, line_ = 0;
    std::array<double, kSizes> scales_{};
    Rgb ink_{};
    bool rim_ = false, through_ = false;
    std::vector<uint32_t> px_;
    std::array<std::vector<Placed>, kSizes> placed_;
    std::array<double, kSizes> digit_{};
};

} // namespace gt2view
