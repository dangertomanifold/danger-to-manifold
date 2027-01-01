#include "licence_card.h"

#include "gt2formats/city_map.h"
#include "gt2formats/hud_assets.h"
#include "gt2formats/licence_pages.h"
#include "gt2formats/units.h"
#include "page_canvas.h"

namespace gt2game {
using namespace page;
namespace lp = gt2::licence_page;
namespace {
struct Licence { const char* label; uint32_t page, tint; };
constexpr Licence kLicences[6] = {{"S", 0x39E, Rgb(77, 134, 189)}, {"IA", 0x39B, Rgb(216, 20, 20)}, {"IB", 0x39C, Rgb(238, 122, 8)},
                                  {"IC", 0x39D, Rgb(35, 150, 44)}, {"A", 0x399, Rgb(208, 24, 24)}, {"B", 0x39A, Rgb(60, 82, 232)}}; // by the career's number

// A part of a picture at `scale`, each pixel the mean of what it covers; its alpha counts.
void Paint(Canvas& c, const gt2::city_map::Image& from, int x, int y, int w, int h, int toX, int toY, double scale) {
    for (int j = 0; j < int(h * scale); j++)
        for (int i = 0; i < int(w * scale); i++) {
            const int x0 = int(i / scale), y0 = int(j / scale), x1 = std::min(w, std::max(x0 + 1, int((i + 1) / scale))), y1 = std::min(h, std::max(y0 + 1, int((j + 1) / scale)));
            uint32_t sum[3]{}, alpha = 0, n = 0;
            for (int v = y0; v < y1; v++)
                for (int u = x0; u < x1; u++, n++) {
                    const uint32_t p = from.rgba[size_t(y + v) * size_t(from.width) + size_t(x + u)], a = p >> 24;
                    for (int k = 0; k < 3; k++) sum[k] += (p >> (8 * k) & 0xFF) * a;
                    alpha += a;
                }
            if (alpha) c.Blend(toX + i, toY + j, Rgb(int(sum[0] / alpha), int(sum[1] / alpha), int(sum[2] / alpha)), alpha / (255.0 * n));
        }
}
// The licence's badge from the picture of its page, cut along its rounded edge.
void Badge(Canvas& c, int licence, int picture, int toX, int toY, double scale) {
    struct Cut { int x, y, w, h, r; };
    const Cut cut = licence >= 4 ? Cut{276, 321, 372, 256, 34} : licence ? Cut{261, 321, 402, 254, 39} : Cut{262, 322, 400, 267, 40};
    Canvas over;
    Paint(over, gt2::city_map::Picture(picture), cut.x, cut.y, cut.w, cut.h, 0, 0, scale);
    const double w = cut.w * scale, h = cut.h * scale, r = cut.r * scale;
    for (int j = 0; j < int(h); j++)
        for (int i = 0; i < int(w); i++) {
            const double dx = std::max({r - (i + .5), i + .5 - (w - r), 0.0}), dy = std::max({r - (j + .5), j + .5 - (h - r), 0.0});
            c.Blend(toX + i, toY + j, over.px[size_t(j) * Canvas::W + size_t(i)], std::clamp(r + .5 - std::hypot(dx, dy), 0.0, 1.0));
        }
}
std::vector<std::string> Wrap(const std::vector<std::string>& lines, int width) { // the disc's text, broken for its narrow frame, as one paragraph
    if (std::string whole; gt2::lang::Current() != gt2::lang::Language::kEnglish) { // a translation is one text, not the disc's lines
        for (const std::string& line : lines) whole += (whole.empty() || line.empty() ? "" : " ") + line;
        if (const std::string said(gt2::lang::Tr(whole)); said != whole) return Wrap({said}, width);
    }
    std::vector<std::string> out{""};
    for (const std::string& line : lines)
        for (size_t at = 0; at < line.size();) {
            const size_t end = std::min(line.find(' ', at), line.size());
            const std::string word = line.substr(at, end - at);
            at = end + 1;
            if (word.empty()) continue;
            const std::string longer = out.back().empty() ? word : out.back() + " " + word;
            if (Canvas::Width(font::kSmall, longer) > width && !out.back().empty()) out.push_back(word);
            else out.back() = longer;
        }
    return out;
}
} // namespace
void licence_art::Medal(Canvas& c, int result, int cx, int cy, double scale) {
    if (result < 1 || result > 4) return;
    const auto& s = lp::kStamps[result - 1];
    Paint(c, lp::Stamps(), s.x, s.y, s.w, s.h, cx - int(s.w * scale / 2), cy - int(s.h * scale / 2), scale);
}
namespace {
using licence_art::Medal;
void Ground(Canvas& c, uint32_t tint) { // the licence's light on black, under the fine grid of the disc's page
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) {
            const double dx = (x - 330) / 520.0, dy = (y - 300) / 330.0, light = std::max(0.0, 1 - std::hypot(dx, dy));
            uint32_t p = Mix(Grey(8), tint, light * light * .42);
            if (x % 20 == 0 || y % 20 == 0) p = Mix(p, Grey(255), (x % 20 < 3 || x % 20 > 17) && (y % 20 < 3 || y % 20 > 17) ? .13 : .045);
            c.px[size_t(y) * Canvas::W + size_t(x)] = p;
        }
}
void Tag(Canvas& c, int x, int y, int w, std::string_view text, uint32_t colour) { // a heading: a band that fades to the right
    for (int j = 0; j < 30; j++)
        for (int i = 0; i < w; i++) c.Blend(x + i, y + j, colour, std::pow(1 - double(i) / w, .7));
    c.Text(font::kSmall, x + 12, y + 2, text, Grey(255));
}
} // namespace

bool LicenceCard::operator==(const LicenceCard& o) const {
    return info.licence == o.info.licence && info.test == o.info.test && info.title == o.info.title && info.carName == o.info.carName && info.carPower == o.info.carPower &&
           info.medals == o.info.medals && info.medalTimes == o.info.medalTimes && info.bestTime == o.info.bestTime && rows == o.rows && selected == o.selected && transmission == o.transmission;
}

LicenceCard LicenceCardOf(const gt2::screens::LicenceMenuView& view) {
    return {view.info, view.rowEnabled, view.list.selection, view.dialog == 1 ? int(view.bar.cursor != 0) : -1};
}

double LicenceCardFade(const gt2::screens::LicenceMenuView& view) {
    const auto& b = view.band;
    const int k = b.anim >= 0 ? b.anim : b.anim < -1 ? ~b.anim : 0;
    return b.steps ? std::clamp(double(k) / b.steps, 0.0, 1.0) : 1.0;
}

std::vector<uint32_t> DrawLicenceCard(const LicenceCard& card) {
    using namespace gt2::screens;
    const LicenceMenuState& s = card.info;
    const Licence& lic = kLicences[std::clamp(s.licence, 0, 5)];
    const uint32_t bright = Mix(lic.tint, Grey(255), .22);
    Canvas c;
    Ground(c, lic.tint);
    // The head, as page::Header but its line in the licence's colour.
    const int titleW = Canvas::Width(font::kLarge, "Classic Tests") + 40;
    c.Text(font::kLarge, 40, 2, "Classic Tests", Grey(226));
    c.Line(0, 64, 48 + titleW, 64, bright, 3), c.Line(48 + titleW, 64, 26 + titleW, 42, bright, 3);
    c.Round(1106, 15, 400, 32, 16, kTag), c.Text(font::kSmall, 1128, 18, "LICENCE", kText);

    // Left: the badge, the test's number (the selector), the rows.
    const auto page = std::find(std::begin(lp::kPages), std::end(lp::kPages), lic.page);
    Badge(c, s.licence, lp::kFirstPicture + int(page - std::begin(lp::kPages)), 40, 100, .6);
    const bool choosing = card.selected == kLicenceTestSelect;
    c.Round(290, 104, 136, 136, 12, Grey(10)), c.Round(290, 104, 136, 136, 12, choosing ? kMain : Mix(bright, Grey(0), .25), 3);
    c.Text(font::kLarge, 358, 114, lic.label, bright, 1), c.Text(font::kLarge, 358, 172, Format("%d", s.test + 1), kText, 1);
    if (choosing)
        for (int side : {-1, 1})
            for (int t = 0; t < 12; t++) c.Line(358 + side * (54 - t), 204 - t * .9, 358 + side * (54 - t), 204 + t * .9, kMain, 1.4);
    constexpr const char* kNames[kLicenceRows] = {"", "Replay", "Start", "Records", "Save Replay", "Demonstration", "Exit"};
    for (int row = 1; row < kLicenceRows; row++) {
        const int y = 270 + (row - 1) * 60;
        const bool on = row == card.selected;
        for (int j = 0; j < 52; j++)
            for (int x = 40; x < 426; x++) c.Blend(x, y + j, on ? Mix(kMain, Rgb(24, 66, 130), j / 52.0) : Mix(Grey(78), Grey(46), j / 52.0), on ? 1 : .94);
        c.Box(40, y, 386, 1, on ? Rgb(170, 208, 255) : Grey(112)), c.Box(40, y, 5, 52, on ? Grey(255) : Mix(lic.tint, Grey(0), .15));
        c.Text(font::kMedium, 62, y + 5, kNames[row], card.rows[size_t(row)] ? on ? Grey(255) : kText : Grey(112));
        if (on) c.cursor[0] = 392, c.cursor[1] = y + 24;
    }

    // Right: the test's name, the ten tests, the car, the times, what to do.
    constexpr int left = 460, right = 1240;
    c.Text(font::kMedium, left, 92, s.title, Grey(255));
    for (int i = 0; i < 10; i++) {
        const int x = left + i * 78 + 2;
        const bool on = i == s.test;
        c.Round(x, 144, 72, 78, 9, on ? Mix(Grey(20), lic.tint, .45) : Grey(14)), c.Round(x, 144, 72, 78, 9, on ? Grey(255) : Mix(lic.tint, Grey(0), .3), on ? 3 : 2);
        c.Text(font::kSmall, x + 8, 146, Format("%d", i + 1), on ? Grey(255) : bright);
        Medal(c, s.medals[size_t(i)], x + 42, 186, .8);
    }
    constexpr int half = 380;
    const auto field = [&](int x, int w, const char* name, uint32_t colour) { c.Round(x, 238, w, 146, 10, Grey(16)), c.Round(x, 238, w, 146, 10, Grey(70), 1.5), Tag(c, x + 8, 246, w - 16, name, colour); };
    field(left, half, "CAR INFO", Rgb(206, 34, 40)), field(left + half + 20, half, "TEST INFO", Rgb(40, 96, 180));
    const char* drive = s.carDrive == 0 ? "FR" : s.carDrive == 2 ? "4WD" : s.carDrive == 3 ? "MR" : s.carDrive == 4 ? "RR" : "FF";
    c.Text(Canvas::Width(font::kMedium, s.carName) > half - 32 ? font::kSmall : font::kMedium, left + 18, 286, s.carName, kText);
    c.Text(font::kMedium, left + 18, 332, drive, kDim);
    c.Text(font::kMedium, left + half - 18, 332, Format(gt2::DisplayPowerText("%dhp").c_str(), gt2::DisplayPower(s.carPower)), kText, 2);
    const int speed = int(uint32_t(s.launchSpeed) * 10000u / 0x3EDDu); // as the disc's text, in mph
    c.Text(font::kSmall, left + half + 38, 287, speed ? Format("Launch Speed at %d mph", speed) : std::string("Standing Start"), kText);
    for (int m = 0; m < 3; m++) {
        const int x = left + half + 30 + m * 120;
        Medal(c, 4 - m, x + 18, 346, .72), c.Text(font::kSmall, x + 40, 335, gt2::FormatRaceTime(s.medalTimes[size_t(m)]), kText);
    }
    c.Round(left, 400, right - left, 244, 10, Grey(16)), c.Round(left, 400, right - left, 244, 10, Grey(70), 1.5);
    c.Box(left + 12, 412, 5, 220, lic.tint);
    const std::vector<std::string> text = Wrap(s.description, right - left - 60);
    const int step = text.size() > 6 ? 30 : 36;
    for (size_t i = 0; i < text.size(); i++) c.Text(font::kSmall, left + 34, 416 + int(i) * step, text[i], Rgb(214, 220, 226));
    if (s.bestTime > 0) c.Text(font::kSmall, left + 34, 599, "YOUR BEST", bright), c.Text(font::kMedium, left + 160, 592, gt2::FormatRaceTime(uint32_t(s.bestTime)), Grey(255));

    if (card.transmission >= 0) { // the choice after Start
        for (uint32_t& p : c.px) p = Mix(p, Grey(0), .62);
        constexpr int x = 430, y = 270;
        Panel(c, x, y, 420, 176, true);
        c.Text(font::kMedium, x + 210, y + 16, "TRANSMISSION", kText, 1);
        c.cursor[0] = -1;
        Pill(c, x + 30, y + 92, 170, 52, "AT", card.transmission == 0), Pill(c, x + 220, y + 92, 170, 52, "MT", card.transmission == 1);
        Footer(c, "{S} Choose   {A} Start   {X} Back");
    } else Footer(c, choosing ? "{S} Change Test   {U} Menu   {A} Select" : "{U} Menu   {A} Select");
    return std::move(c.px);
}
} // namespace gt2game
