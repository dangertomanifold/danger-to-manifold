#include "achievements_page.h"

#include <array>
#include <utility>

#include "game/career/achievements.h"
#include "page_canvas.h"

namespace gt2game {
using namespace page;
namespace feats = gt2::career::feats;
namespace {
using Points = std::vector<std::array<double, 2>>;
constexpr uint32_t kAmber = Rgb(78, 156, 255), kGone = Rgb(74, 80, 88), kFaint = Rgb(125, 132, 140);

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
void Badge(Canvas& c, int x, int y, int w, int h, uint32_t colour, bool hidden) {
    c.Round(x, y, w, h, 9, Rgb(11, 12, 15)), c.Round(x, y, w, h, 9, colour, 3);
    if (hidden) c.Text(font::kLarge, x + w / 2, y + (h - font::kLarge.height) / 2, "?", colour, 1);
    else DrawCup(c, x + w * .15, y + (h - w * .7) / 2, w * .7, colour);
}
void Bar(Canvas& c, int x, int y, int w, int h, double share) {
    c.Round(x, y, w, h, 3, Rgb(90, 95, 101)), c.Round(x + 1, y + 1, w - 2, h - 2, 2, Rgb(13, 20, 28));
    if (const int full = int((w - 4) * std::clamp(share, 0.0, 1.0)); full > 0) c.Round(x + 2, y + 2, full, h - 4, 1, kAmber);
}
void Ground(Canvas& c) { // night blue with a fine grid, as Game Status
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) {
            const double d = std::hypot((x - 640) / 700.0, (y - 313) / 380.0), light = std::clamp(1 - d, 0.0, 1.0);
            const int grid = x % 26 == 0 || y % 26 == 0 ? 6 : 0;
            c.px[size_t(y) * Canvas::W + size_t(x)] = Rgb(7 + int(6 * light) + grid, 8 + int(24 * light) + grid, 10 + int(46 * light) + grid);
        }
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
    Ground(c);
    const int got = feats::Unlocked();
    Badge(c, 40, 24, 100, 110, kAmber, false);
    c.Text(large, 164, 34, "ACHIEVEMENTS", kText);
    Bar(c, 164, 113, 786, 18, double(got) / int(feats::kCount));
    c.Text(medium, 1240, 101, Format("%d / %d UNLOCKED", got, int(feats::kCount)), kText, 2);
    // Where we are, as on the pages of My Home.
    c.Round(730, 27, 300, 41, 20, Grey(8)), c.Round(733, 30, 300, 35, 17, Grey(84)), c.Text(small, 753, 35, "HOME", kText);
    c.Round(917, 27, 420, 41, 20, Grey(8)), c.Round(920, 30, 420, 35, 17, kTag), c.Text(small, 942, 35, "ACHIEVEMENTS", kText);
    for (int i = 0; i < feats::kCategoryCount; i++) {
        const int y = kListY + i * 79;
        const bool on = i == category_;
        c.Round(40, y, 260, 69, 7, on ? Rgb(170, 208, 255) : Grey(52)), c.Round(42, y + 2, 256, 65, 6, on ? Rgb(38, 98, 186) : Rgb(20, 24, 29));
        c.Text(medium, 56, y + 15, Shorter(medium, feats::kCategories[i], 180), kText);
        c.Text(small, 286, y + 22, Format("%d/%d", feats::Unlocked(i), feats::Total(i)), on ? Grey(255) : Rgb(174, 180, 187), 2);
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
        c.Round(x, y, cardW, kCardH, 8, on ? Rgb(78, 156, 255) : Grey(48)), c.Round(x + 2, y + 2, cardW - 4, kCardH - 4, 7, on ? Rgb(11, 17, 27) : Rgb(9, 11, 14));
        Badge(c, x + 15, y + 14, 75, 80, on ? kAmber : kGone, hidden);
        if (hidden) {
            c.Text(medium, tx, y + 18, "? ? ?", kFaint), c.Text(small, tx, y + 61, "Hidden until you unlock it", kFaint);
            continue;
        }
        c.Text(medium, tx, y + 5, Shorter(medium, a.name, room), on ? kText : Rgb(174, 180, 187));
        c.Text(small, tx, y + 46, Shorter(small, a.how, room), on ? Rgb(226, 229, 232) : Rgb(154, 161, 169));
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
        c.Round(1231, kListY, 9, h, 4, Rgb(30, 34, 40)), c.Round(1231, kListY + h * top_ / rows, 9, h * kShown / rows, 4, kAmber);
    }
    c.Box(0, 644, Canvas::W, 76, Rgb(7, 9, 12)), c.Box(0, 644, Canvas::W, 2, kAmber);
    c.money = money_;
    Footer(c, std::string("{LB}{RB} category     ") + (scrolls ? "{U}more     " : "") + "{X}back     " + Format("day %d", days_));
    return std::move(c.px);
}

std::vector<uint32_t> ToastPixels(const page::Canvas& c) { // the top left corner with round edges and a little of the picture behind
    std::vector<uint32_t> out(size_t(kToastW) * kToastH);
    for (int y = 0; y < kToastH; y++)
        for (int x = 0; x < kToastW; x++) {
            const double dx = std::max({12 - (x + .5), x + .5 - (kToastW - 12), 0.0}), dy = std::max({12 - (y + .5), y + .5 - (kToastH - 12), 0.0});
            const uint32_t v = c.px[size_t(y) * Canvas::W + size_t(x)] & 0xFFFFFF;
            const double solid = v == (Rgb(7, 9, 12) & 0xFFFFFF) ? .93 : 1;
            out[size_t(y) * kToastW + size_t(x)] = v | uint32_t(std::lround(255 * solid * std::clamp(12.5 - std::hypot(dx, dy), 0.0, 1.0))) << 24;
        }
    return out;
}

std::vector<uint32_t> DrawAchievementToast(int id, int unlocked) {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const auto& a = feats::Of(id);
    c.Box(0, 0, kToastW, kToastH, Rgb(7, 9, 12));
    c.Round(0, 0, kToastW, kToastH, 12, Rgb(78, 156, 255), 3);
    Badge(c, 18, 16, 98, 104, kAmber, false);
    c.Text(small, 136, 12, feats::Hidden(id) ? "HIDDEN ACHIEVEMENT UNLOCKED" : "ACHIEVEMENT UNLOCKED", kAmber);
    c.Text(small, kToastW - 20, 12, Format("%d / %d", unlocked, int(feats::kCount)), Rgb(196, 201, 207), 2);
    c.Text(medium, 136, 44, Shorter(medium, a.name, kToastW - 156), kText);
    c.Text(small, 136, 92, Shorter(small, a.how, kToastW - 156), Rgb(226, 229, 232));
    return ToastPixels(c);
}
} // namespace gt2game
