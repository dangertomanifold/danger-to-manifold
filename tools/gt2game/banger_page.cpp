#include "banger_page.h"

#include <algorithm>

#include "gt2formats/units.h"
#include "page_canvas.h"

namespace gt2game {
using namespace page;
namespace {
const uint32_t kCard = Rgb(196, 156, 106), kCardDark = Rgb(158, 121, 78), kInk = Rgb(34, 30, 30), kInkDim = Rgb(92, 70, 48), kPen = Rgb(180, 34, 22), kGreenPen = Rgb(26, 96, 44),
               kPaper = Rgb(238, 232, 206), kTape = Rgb(206, 198, 170);
const auto &kSmall = font::kSmall, &kMedium = font::kMedium;

void Shed(Canvas& c) { // the wall of Backyard Mods
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) c.px[size_t(y) * Canvas::W + size_t(x)] = x % 160 < 3 ? Rgb(12, 9, 7) : Mix(Rgb(44, 33, 24), Rgb(30, 22, 16), ((x / 160) * 37 % 11 + (y * 3 + x / 9) % 13) / 24.0);
}
void Cardboard(Canvas& c, int x, int y, int w, int h, uint32_t colour) {
    for (int j = 0; j < h; j++) {
        const auto torn = [&](int k) { return int((uint32_t(k / 3 + x * 7) * 2654435761u >> 28) / 4); };
        for (int i = torn(j), right = w - torn(j + 999); i < right; i++) c.Blend(x + i, y + j, j % 7 == 0 ? Mix(colour, kCardDark, .3) : colour, 1);
    }
}
void Ink(Canvas& c, const font::Font& f, int x, int y, std::string_view s, uint32_t colour, int align = 0) { c.Text(f, x, y, s, colour, align); }
std::string Fit(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && (Canvas::Width(f, s + "...") > width || (uint8_t(s.back()) & 0x80))) s.pop_back();
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + "...";
}
std::string Hp(int ps) { return std::to_string(gt2::DisplayPower(ps)) + " " + gt2::PowerWord(); }
void Tick(Canvas& c, int x, int y, bool ok) { // by hand, with a felt pen
    if (ok) c.Line(x, y + 11, x + 8, y + 19, kGreenPen, 4), c.Line(x + 8, y + 19, x + 23, y, kGreenPen, 4);
    else c.Line(x + 1, y + 1, x + 20, y + 19, kPen, 4), c.Line(x + 20, y, x + 1, y + 19, kPen, 4);
}
void Button(Canvas& c, int x, int y, int w, int h, std::string_view text, bool on, bool off = false) {
    for (int j = 0; j < h; j++) c.Box(x, y + j, w, 1, off ? Grey(44) : on ? Mix(kMain, Rgb(24, 66, 130), double(j) / h) : Mix(Grey(78), Grey(46), double(j) / h));
    c.Box(x, y, w, 1, on && !off ? Rgb(170, 208, 255) : Grey(112)), c.Box(x, y, 5, h, on ? Grey(255) : kMain);
    const auto& f = Canvas::Width(kMedium, text) > w - 60 ? kSmall : kMedium;
    c.Text(f, x + 24, y + (h - f.height) / 2, text, off ? Grey(120) : on ? Grey(255) : kText);
    if (on) c.cursor[0] = x + w - 34, c.cursor[1] = y + h / 2 - 4;
}
void Dark(Canvas& c, int x, int y, int w, int h, std::string_view name) {
    c.Round(x, y, w, h, 10, Rgb(20, 16, 13)), c.Round(x, y, w, h, 10, Rgb(104, 82, 58), 1.5);
    c.Text(kSmall, x + 18, y + 8, name, kCard);
}
} // namespace

std::vector<uint32_t> BangerPage::Draw() const {
    Canvas c;
    Shed(c);
    Header(c, "Banger Cup", car, money);

    // The two classes, the car's own in light.
    for (int i = 0; i < 2; i++) {
        const auto& g = groups[size_t(i)];
        const bool mine = i == group;
        const std::string who = Format(i ? "over %d hp" : "up to %d hp", gt2::DisplayPower(g.power)), shown = gt2::lang::Tr(who).data();
        const int x = 40 + i * 300, w = 288;
        Cardboard(c, x, 80, w, 104, mine ? Rgb(232, 194, 132) : Mix(kCardDark, Grey(30), .12));
        if (mine) c.Frame(x - 2, 78, w + 4, 108, kMain, 3);
        Ink(c, kSmall, x + 16, 88, g.name, kInk), Ink(c, kSmall, x + 16, 118, shown.substr(0, shown.size() - 2) + gt2::PowerWord(), mine ? kInkDim : kInk);
        Ink(c, kSmall, x + 16, 148, mine ? "Your car runs here" : g.course, mine ? kGreenPen : kInk);
        if (g.won) Ink(c, kSmall, x + w - 16, 88, "Won", kGreenPen, 2);
    }

    // The scrutineer's slip.
    constexpr int kX = 40, kW = 588, kTop = 204;
    const int kStep = checks.size() > 4 ? 44 : 54;
    const int high = 52 + int(checks.size()) * kStep + 8;
    c.Box(kX + 7, kTop + 7, kW, high, Rgb(16, 12, 9)), c.Box(kX, kTop, kW, high, kPaper), c.Box(kX, kTop, 8, high, kPen), c.Box(kX + 250, kTop - 10, 90, 22, kTape);
    Ink(c, kSmall, kX + 26, kTop + 14, "Scrutineering", kPen), c.Box(kX + 26, kTop + 44, kW - 50, 2, kInkDim);
    for (size_t i = 0; i < checks.size(); i++) {
        const auto& k = checks[i];
        const int y = kTop + 54 + int(i) * kStep;
        Tick(c, kX + 28, y + 11, k.ok);
        const std::string right = k.ok ? k.state : k.price ? "$" + std::to_string(k.price) : k.state;
        const int room = kW - 120 - Canvas::Width(kSmall, right);
        Ink(c, kSmall, kX + 68, y + 8, Fit(kSmall, k.what, room), kInk), Ink(c, kSmall, kX + kW - 24, y + 8, right, k.ok ? kInkDim : kPen, 2);
        if (i + 1 < checks.size()) c.Box(kX + 26, y + kStep - 6, kW - 50, 1, Mix(kPaper, kInkDim, .35));
    }

    // One button does it all.
    const int bill = Bill();
    const std::string go = Out() ? "This car stays out" : bill ? Format("Fit the lot, $%d, and race", bill) : Missing() ? "Fit it and race" : "Start Race";
    Button(c, kX, 506, kW, 76, go, selected == 0, Out() || bill > money);
    Button(c, kX, 594, kW, 50, "Leave", selected == 1);

    // The course, the field, the money.
    constexpr int kR = 652, kRw = 588;
    const auto& g = groups[size_t(group)];
    Dark(c, kR, 80, kRw, 250, g.course);
    DrawCourse(c, race, kR + 26, 130, 330, 178);
    const auto fact = [&](int y, const char* name, const std::string& value) { c.Text(kSmall, kR + 400, y, name, kDim), c.Text(kMedium, kR + 400, y + 24, value, kText); };
    fact(112, "Laps", std::to_string(g.laps)), fact(184, "In all", Format("%.1f km", race.lapKm * g.laps));
    c.Text(kSmall, kR + 400, 258, "Parts wear out", kDim), c.Text(kSmall, kR + 400, 284, "much faster", kWarn);
    Dark(c, kR, 342, kRw / 2 + 40, 302, "Against");
    for (size_t i = 1; i < std::min<size_t>(race.field.size(), 6); i++) {
        const int y = 382 + int(i - 1) * 50;
        c.Text(kSmall, kR + 18, y, Fit(kSmall, race.field[i].name, 292), kText), c.Text(kSmall, kR + 18, y + 22, Hp(race.field[i].power), kDim);
    }
    const int mx = kR + kRw / 2 + 52, mw = kRw / 2 - 52;
    Dark(c, mx, 342, mw, 196, "Prizes");
    for (int i = 0; i < 6; i++) {
        static constexpr uint32_t kMedals[] = {Rgb(248, 200, 60), Rgb(200, 206, 214), Rgb(206, 128, 66)};
        c.Text(kSmall, mx + 18, 376 + i * 26, std::to_string(i + 1), i < 3 ? kMedals[i] : kDim), c.Text(kSmall, mx + mw - 18, 376 + i * 26, "$" + Thousands(race.prizes[size_t(i)]), i ? kText : Grey(255), 2);
    }
    Cardboard(c, mx, 550, mw, 94, kCard);
    Ink(c, kSmall, mx + mw / 2, 562, "Still runs at the finish", kInk, 1), Ink(c, kMedium, mx + mw / 2, 590, Format("+$%d", home), kGreenPen, 1);
    Footer(c, "{U} Choose     {A} Select     {X} Leave");
    return std::move(c.px);
}

std::vector<uint32_t> BangerResult::Draw() const {
    Canvas c;
    Shed(c);
    Header(c, "Banger Cup", car, money);
    const bool there = place > 0;
    static constexpr const char* kPlaces[] = {"", "1st", "2nd", "3rd", "4th", "5th", "6th"};
    Cardboard(c, 40, 80, 400, 300, kCard);
    Ink(c, kMedium, 240, 96, there ? "It made it home" : gaveUp ? "You gave up" : "It died out there", there ? kGreenPen : kPen, 1);
    Ink(c, font::kLarge, 240, 144, there ? std::string(kPlaces[std::clamp(place, 0, 6)]) : Format("%d / %d", done, laps), kInk, 1);
    const auto line = [&](int y, const char* what, int sum) { Ink(c, kSmall, 64, y, what, kInkDim), Ink(c, kSmall, 416, y, "$" + Thousands(sum), kInk, 2); };
    line(226, "Prize", prize), line(256, "Still runs at the finish", home);
    c.Box(64, 290, 352, 2, kInkDim), line(302, "Total", prize + home);

    Dark(c, 460, 80, 780, 300, "What happened");
    for (size_t i = 0; i < std::min<size_t>(events.size(), 5); i++) {
        const int y = 130 + int(i) * 52;
        c.Round(478, y - 2, 92, 30, 15, events[i].bad ? kTag : Grey(70)), c.Text(kSmall, 524, y + 2, Format("lap %d", events[i].lap), kText, 1);
        c.Text(kSmall, 588, y - 8, events[i].what, kText), c.Text(kSmall, 588, y + 15, events[i].effect, kDim);
    }

    c.Box(47, 407, 1200, 240, Rgb(16, 12, 9)), c.Box(40, 400, 1200, 240, kPaper), c.Box(40, 400, 8, 240, kPen);
    Ink(c, kSmall, 66, 412, "What is left of it", kPen), c.Box(66, 442, 1150, 2, kInkDim);
    for (size_t i = 0; i < std::min<size_t>(parts.size(), 8); i++) {
        const int x = 66 + int(i / 4) * 590, y = 454 + int(i % 4) * 45, w = 250, at = x + 230;
        const auto& p = parts[i];
        const double left = 1 - p.after;
        Ink(c, kSmall, x, y, p.name, kInk);
        c.Box(at, y + 9, w, 14, Mix(kPaper, kInkDim, .25)), c.Box(at, y + 9, int(w * (1 - p.before)), 14, Mix(kPaper, kInkDim, .55)), c.Box(at, y + 9, int(w * left), 14, left < .25 ? kPen : left < .5 ? Rgb(196, 130, 20) : kGreenPen);
        Ink(c, kSmall, at + w + 74, y, p.after >= 1 ? "dead" : Format("%.0f%%", left * 100), left < .25 ? kPen : kInk, 2);
    }
    Footer(c, "{A} Continue     The Workshop mends it");
    return std::move(c.px);
}
} // namespace gt2game
