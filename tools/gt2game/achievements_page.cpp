#include "achievements_page.h"

#include <array>
#include <utility>

#include "game/career/achievements.h"
#include "gt2view/see_through.h"
#include "page_canvas.h"

namespace gt2game {
using namespace page;
namespace feats = gt2::career::feats;
namespace {
using Points = std::vector<std::array<double, 2>>;
constexpr uint32_t kGone = Grey(100), kFaint = Grey(130), kClear = Rgb(1, 2, 3); // kClear = nothing there, on a toast

const std::vector<Points>& Cup() { // 100 x 100 units: the outline, then the two handles' holes
    static const std::vector<Points> cup = [] {
        const auto curve = [](Points& p, double cx, double cy, double x, double y) {
            const auto [x0, y0] = p.back();
            for (int i = 1; i <= 8; i++) {
                const double t = i / 8.0, u = 1 - t;
                p.push_back({u * u * x0 + 2 * u * t * cx + t * t * x, u * u * y0 + 2 * u * t * cy + t * t * y});
            }
        };
        Points body{{28, 14}, {72, 14}, {72, 24}, {92, 24}}, left{{16, 32}}, right{{84, 32}, {72, 32}, {70, 51}};
        curve(body, 92, 54, 67, 60), curve(body, 63, 70, 56, 73);
        for (const auto& p : Points{{56, 82}, {68, 82}, {68, 94}, {32, 94}, {32, 82}, {44, 82}, {44, 73}}) body.push_back(p);
        curve(body, 37, 70, 33, 60), curve(body, 8, 54, 8, 24), body.push_back({28, 24});
        curve(left, 18, 47, 30, 51), left.push_back({28, 32});
        curve(right, 82, 47, 84, 32);
        return std::vector<Points>{body, left, right};
    }();
    return cup;
}
void DrawCup(Canvas& c, double x, double y, double size, uint32_t colour) {
    constexpr int n = 4;
    const double k = size / 100;
    for (int j = int(y); j < y + size; j++)
        for (int i = int(x); i < x + size; i++) {
            int hits = 0;
            for (int s = 0; s < n * n; s++) {
                const double px = (i + (s % n + .5) / n - x) / k, py = (j + (s / n + .5) / n - y) / k;
                bool in = false;
                for (const Points& shape : Cup())
                    for (size_t a = 0, b = shape.size() - 1; a < shape.size(); b = a++)
                        if ((shape[a][1] > py) != (shape[b][1] > py) && px < (shape[b][0] - shape[a][0]) * (py - shape[a][1]) / (shape[b][1] - shape[a][1]) + shape[a][0]) in = !in;
                hits += in;
            }
            c.Blend(i, j, colour, hits / double(n * n));
        }
}
void Badge(Canvas& c, int x, int y, int w, int h, uint32_t colour, uint32_t ink, bool hidden) { // the cup on its leaning plate
    c.Plate(x, y, w, h, colour, 3, 4, .12);
    if (hidden) c.Text(font::kLarge, x + w / 2, y + (h - font::kLarge.height) / 2, "?", ink, 1);
    else DrawCup(c, x + w * .15, y + (h - w * .7) / 2, w * .7, ink);
}
void Bar(Canvas& c, int x, int y, int w, int h, double share) {
    c.Box(x, y, w, h, kText), c.Box(x + 2, y + 2, w - 4, h - 4, kLine);
    if (const int full = int((w - 4) * std::clamp(share, 0.0, 1.0)); full > 0) c.Box(x + 2, y + 2, full, h - 4, kMain);
}
constexpr int kListX = 319, kListY = 157, kRow = 118, kCardH = 109, kShown = 4;

std::string Shorter(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && (Canvas::Width(f, s + "...") > width || (uint8_t(s.back()) & 0x80))) s.pop_back();
    return s + "...";
}
} // namespace

int AchievementsPage::Rows() const { return (feats::Total(category_) + 1) / 2; }
bool AchievementsPage::Category(int by) {
    category_ = (category_ + by + feats::kCategoryCount) % feats::kCategoryCount, top_ = 0;
    return true;
}
bool AchievementsPage::Move(int by) {
    const int to = std::clamp(top_ + by, 0, std::max(0, Rows() - kShown));
    return std::exchange(top_, to) != to;
}

std::vector<uint32_t> AchievementsPage::Draw() const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;
    const int got = feats::Unlocked();
    Badge(c, 40, 24, 92, 108, kCoin, kText, false);
    c.Text(large, 158, 26, "ACHIEVEMENTS", kText);
    const int w = Canvas::Width(large, "ACHIEVEMENTS") + 40;
    c.Slab(150, 74, w, 6, kTeal), c.Slab(150, 80, w - 20, 5, kSteel);
    Bar(c, 158, 109, 772, 20, double(got) / int(feats::kCount));
    c.Text(medium, 1240, 101, Format("%d / %d UNLOCKED", got, int(feats::kCount)), kText, 2);
    // Where we are, as on the pages of the Lock-Up.
    const int red = Canvas::W - Canvas::Width(small, "ACHIEVEMENTS") - 76, home = red - Canvas::Width(small, "THE LOCK-UP") - 40;
    c.Plate(home, 14, red - home + 12, 34, Grey(50), 3, 4), c.Text(small, home + 20, 18, "THE LOCK-UP", kText);
    c.Plate(red, 14, 400, 34, kTag, 3, 4), c.Text(small, red + 22, 18, "ACHIEVEMENTS", kWhite);
    for (int i = 0; i < feats::kCategoryCount; i++) {
        const int y = kListY + i * 79;
        const bool on = i == category_;
        c.Plate(46, y, 248, 66, on ? kMain : kPanel, 3, on ? 5 : 0, .12);
        c.Text(medium, 56, y + 15, Shorter(medium, feats::kCategories[i], 180), on ? kWhite : kText);
        c.Text(small, 286, y + 22, Format("%d/%d", feats::Unlocked(i), feats::Total(i)), on ? kWhite : kDim, 2);
    }
    const bool scrolls = Rows() > kShown;
    const int cardW = scrolls ? 441 : 451, step = cardW + 19;
    int n = 0;
    for (int id = 0; id < feats::kCount; id++) {
        const auto& a = feats::Of(id);
        if (a.category != category_) continue;
        const int row = n / 2 - top_, column = n % 2;
        n++;
        if (row < 0 || row >= kShown) continue;
        const int x = kListX + column * step, y = kListY + row * kRow, tx = x + 105, room = cardW - 105 - 14;
        const bool on = feats::Has(id), hidden = !on && feats::Hidden(id);
        if (on) c.Round(x + 4, y + 4, cardW, kCardH, 8, kText);
        c.Round(x, y, cardW, kCardH, 8, on ? kText : kLine), c.Round(x + (on ? 3 : 2), y + (on ? 3 : 2), cardW - (on ? 6 : 4), kCardH - (on ? 6 : 4), 6, on ? kPanel : Grey(20));
        Badge(c, x + 15, y + 14, 75, 80, on ? kCoin : kPanel, on ? kText : kGone, hidden);
        if (hidden) {
            c.Text(medium, tx, y + 18, "? ? ?", kFaint), c.Text(small, tx, y + 61, "Hidden until you unlock it", kFaint);
            continue;
        }
        c.Text(medium, tx, y + 5, Shorter(medium, a.name, room), on ? kText : kDim);
        c.Text(small, tx, y + 46, Shorter(small, a.how, room), on ? Grey(190) : kDim);
        if (on) c.Text(small, tx, y + 75, "Unlocked", kGood);
        else if (a.target > 1) {
            const double p = feats::Progress(id);
            const std::string text = Thousands(int(p)) + " / " + Thousands(a.target) + a.unit;
            Bar(c, tx, y + 82, room - Canvas::Width(small, text) - 14, 13, p / a.target);
            c.Text(small, x + cardW - 14, y + 75, text, kText, 2);
        } else c.Text(small, tx, y + 75, "Locked", kFaint);
    }
    if (scrolls) {
        const int h = kShown * kRow - (kRow - kCardH), rows = Rows();
        c.Round(1231, kListY, 9, h, 4, kLine), c.Round(1231, kListY + h * top_ / rows, 9, h * kShown / rows, 4, kMain);
    }
    c.money = money_;
    Footer(c, std::string("{LB}{RB} category     ") + (scrolls ? "{U}more     " : "") + "{X}back     " + Format("day %d", days_));
    return std::move(c.px);
}

void ToastPlate(page::Canvas& c, uint32_t colour) { // a leaning sticker, its left end in `colour`
    c.Box(0, 0, kToastW, kToastH, kClear);
    c.Plate(12, 3, kToastW - 30, kToastH - 14, kPanel, 4, 7), c.Slab(16, 7, 110, kToastH - 22, colour), c.Slab(126, 7, 4, kToastH - 22, kText);
}

std::vector<uint32_t> ToastPixels(const page::Canvas& c, uint32_t colour) { // the top left corner; nothing where ToastPlate left nothing
    Canvas plate;
    ToastPlate(plate, colour);
    std::vector<uint32_t> out(size_t(kToastW) * kToastH);
    for (int y = 0; y < kToastH; y++)
        for (int x = 0; x < kToastW; x++) {
            const size_t at = size_t(y) * Canvas::W + size_t(x);
            const uint32_t v = c.px[at];
            out[size_t(y) * kToastW + size_t(x)] = v == kClear ? 0 : gt2view::SeeThrough(v, plate.px[at]);
        }
    return out;
}

std::vector<uint32_t> DrawAchievementToast(int id, int unlocked) {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const auto& a = feats::Of(id);
    ToastPlate(c, kCoin);
    DrawCup(c, 30, (kToastH - 11 - 82) / 2, 82, kText);
    const std::string what = feats::Hidden(id) ? "HIDDEN ACHIEVEMENT UNLOCKED" : "ACHIEVEMENT UNLOCKED";
    c.Slab(146, 14, Canvas::Width(small, what) + 28, 28, kTag), c.Text(small, 160, 15, what, kWhite);
    c.Text(small, kToastW - 32, 15, Format("%d / %d", unlocked, int(feats::kCount)), kDim, 2);
    c.Text(medium, 148, 45, Shorter(medium, a.name, kToastW - 190), kText);
    c.Text(small, 144, 89, Shorter(small, a.how, kToastW - 190), Grey(190));
    return ToastPixels(c, kCoin);
}
} // namespace gt2game
