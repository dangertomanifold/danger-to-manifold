#include "pause_panel.h"

#include "page_canvas.h"

namespace gt2game {
namespace {
using namespace page;
constexpr uint32_t kRowGround = Rgb(24, 29, 40), kDark = Rgb(8, 14, 26);
constexpr int kTop = 116, kEdge = 22;

// Only the ground lets the race through: letters and lines are solid.
PanelPicture Cut(const Canvas& c, int w, int h) {
    PanelPicture out{w, h, std::vector<uint32_t>(size_t(w) * size_t(h))};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const double r = 10, dx = std::max({r - (x + .5), x + .5 - (w - r), 0.0}), dy = std::max({r - (y + .5), y + .5 - (h - r), 0.0});
            const uint32_t v = c.px[size_t(y) * Canvas::W + size_t(x)];
            const double solid = v == kBack ? .82 : v == kRowGround ? .9 : 1;
            out.px[size_t(y) * size_t(w) + size_t(x)] = (v & 0xFFFFFF) | uint32_t(std::lround(255 * solid * std::clamp(r + .5 - std::hypot(dx, dy), 0.0, 1.0))) << 24;
        }
    return out;
}
std::string Fitted(const font::Font& f, std::string s, int room) { // cut at the end, whole letters
    if (Canvas::Width(f, s) <= room) return s;
    while (!s.empty() && Canvas::Width(f, s + "...") > room) {
        while (s.size() > 1 && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();
        s.pop_back();
    }
    return s + "...";
}
void Title(Canvas& c, int w, const std::string& text) {
    c.Text(font::kLarge, kEdge + 6, 18, text, Grey(240));
    const int y = 96, slant = kEdge + 30 + Canvas::Width(font::kLarge, text); // the line under the menus' titles
    c.Line(kEdge, y, slant, y, kMain, 4), c.Line(slant, y, slant + 16, y - 16, kMain, 4), c.Line(slant + 16, y - 16, w - kEdge, y - 16, kMainDark, 3);
}
void Icon(Canvas& c, PauseIcon icon, double x, double y, uint32_t ink) {
    const auto l = [&](double a, double b, double d, double e, double width = 3.4) { c.Line(x + a, y + b, x + d, y + e, ink, width); };
    switch (icon) {
    case PauseIcon::kResume: for (int i = 0; i <= 24; i++) l(-10 + i, -15 + i * .625, -10 + i, 15 - i * .625, 1.8); break;
    case PauseIcon::kPhoto:
        l(-19, -9, 19, -9), l(-19, 14, 19, 14), l(-19, -9, -19, 14), l(19, -9, 19, 14), l(-8, -10, -4, -16), l(-4, -16, 5, -16), l(5, -16, 9, -10);
        c.Arc(x, y + 2, 5.5, 8.8, -181, 181, ink);
        break;
    case PauseIcon::kGauges: c.Arc(x, y + 3, 15.5, 19, -125, 125, ink), l(0, 4, 9, -7), c.Arc(x, y + 3, 0, 3.6, -181, 181, ink); break;
    case PauseIcon::kMenu:
        for (int i = 0; i < 3; i++) l(-18, -12 + i * 12, 18, -12 + i * 12, 3);
        c.Arc(x - 7, y - 12, 0, 5.6, -181, 181, ink), c.Arc(x + 8, y, 0, 5.6, -181, 181, ink), c.Arc(x - 3, y + 12, 0, 5.6, -181, 181, ink);
        break;
    case PauseIcon::kExit: c.Arc(x, y + 1, 13.5, 17, 35, 181, ink), c.Arc(x, y + 1, 13.5, 17, -181, -35, ink), l(0, -17, 0, 0, 3.6); break;
    case PauseIcon::kBack: l(-16, 0, 16, 0), l(-16, 0, -5, -11), l(-16, 0, -5, 11); break;
    default: break;
    }
}
} // namespace

PanelPicture DrawPausePanel(const PausePanel& p) {
    Canvas c;
    const auto& f = font::kMedium;
    constexpr int kRow = 72, kStep = 82;
    bool values = false;
    for (const auto& r : p.rows) values |= !r.value.empty();
    int w = values ? 820 : 600;
    for (const auto& r : p.rows) w = std::max(w, 170 + Canvas::Width(f, r.text) + (r.value.empty() ? 0 : 130 + Canvas::Width(f, r.value)));
    w = std::min(w, int(Canvas::W));
    const int count = std::min(int(p.rows.size()), 7), h = kTop + count * kStep + kEdge - 10;
    Title(c, w, p.title);
    for (int i = 0; i < count; i++) {
        const auto& r = p.rows[size_t(i)];
        const int y = kTop + i * kStep, ty = y + (kRow - f.height) / 2 + 2;
        const bool on = i == p.selected, leaves = r.icon == PauseIcon::kExit;
        c.Round(kEdge, y, w - 2 * kEdge, kRow, 8, on ? kMain : kRowGround);
        if (!on) c.Round(kEdge, y, w - 2 * kEdge, kRow, 8, kMainDark, 2);
        const uint32_t ink = on ? kDark : kText;
        Icon(c, r.icon, kEdge + 46, y + kRow / 2, on ? kDark : leaves ? kTag : kMain);
        c.Text(f, kEdge + 92, ty, r.text, ink);
        if (r.value.empty()) continue;
        const int right = w - kEdge - 44, wide = Canvas::Width(f, r.value);
        c.Text(f, right, ty, r.value, on ? kDark : kMain, 2);
        if (on)
            for (int k = 0; k <= 11; k++) { // it turns with left and right
                const double x0 = right - wide - 26 + k, x1 = right + 24 - k, y0 = y + kRow / 2;
                c.Line(x0, y0 - k, x0, y0 + k, kDark, 1.6), c.Line(x1, y0 - k, x1, y0 + k, kDark, 1.6);
            }
    }
    return Cut(c, w, h);
}

PanelPicture DrawResultPanel(const ResultPanel& p) {
    Canvas c;
    const auto& f = font::kMedium;
    constexpr int kRow = 60, kStep = 68, w = 1120;
    const int count = std::min(std::max(p.of, int(p.rows.size())), 8), h = kTop + count * kStep + kEdge - 8;
    Title(c, w, p.title);
    for (int i = 0; i < std::min(count, int(p.rows.size())); i++) {
        const auto& r = p.rows[size_t(i)];
        const int y = kTop + i * kStep, ty = y + (kRow - f.height) / 2 + 2;
        c.Round(kEdge, y, w - 2 * kEdge, kRow, 8, r.player ? kMain : kRowGround);
        if (!r.player) c.Round(kEdge, y, w - 2 * kEdge, kRow, 8, kMainDark, 2);
        const int value = Canvas::Width(f, r.value);
        c.Text(f, kEdge + 46, ty, std::to_string(p.first + i), r.player ? kDark : kMain, 1);
        c.Text(f, kEdge + 92, ty, Fitted(f, r.name, w - 2 * kEdge - 92 - 60 - value), r.player ? kDark : kText);
        c.Text(f, w - kEdge - 26, ty, r.value, r.player ? kDark : Grey(240), 2);
    }
    return Cut(c, w, h);
}
} // namespace gt2game
