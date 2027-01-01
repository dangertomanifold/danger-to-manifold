#include <algorithm>

#include "gt2formats/semi_auto.h"
#include "gt2formats/units.h"
#include "page_canvas.h"
#include "two_players.h"

namespace gt2game::duo {
using namespace page;
namespace {
const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;

std::string Fit(const font::Font& f, std::string s, int room) {
    if (Canvas::Width(f, s) <= room) return s;
    if (gt2::BriefGearbox(s) && Canvas::Width(f, s) <= room) return s;
    while (!s.empty() && Canvas::Width(f, s + "...") > room) {
        while (s.size() > 1 && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();
        s.pop_back();
    }
    return s + "...";
}
std::string Hp(int ps) { return Format("%d ", gt2::DisplayPower(ps)) + gt2::PowerWordUp(); }
std::string Time(int ms) { return ms > 0 ? Format("%d:%02d.%03d", ms / 60000, ms / 1000 % 60, ms % 1000) : std::string("-"); }
// A button as this player has it.
std::string Key(bool keyboard, const char* pad) {
    if (!keyboard) return std::string("{") + pad + "}";
    return *pad == 'A' ? "Enter" : *pad == 'X' ? "Esc" : *pad == 'Y' ? "Tab" : "W A S D";
}
constexpr const char* kDrives[] = {"FR", "FF", "4WD", "MR", "RR"};

void Half(Canvas& c, const Lobby& l, int p) {
    const Side& s = l.sides[size_t(p)];
    const int x = p ? 650 : 40, w = 590, in = x + 24, right = x + w - 24;
    sonyPad = s.sony;
    Panel(c, x, 82, w, 570, s.ready);
    c.Text(medium, in, 96, p ? "PLAYER 2" : "PLAYER 1", s.joined ? kMain : kText);
    c.Text(small, right, 104, p ? "Bottom half of the screen" : "Top half of the screen", kDim, 2);
    c.Box(in, 144, w - 48, 2, kLine);
    if (!s.joined) {
        c.Text(medium, x + w / 2, 312, "Press {A} to join", kText, 1);
        if (!l.sides[size_t(1 - p)].keyboard) c.Text(small, x + w / 2, 366, "or Enter on the keyboard", kDim, 1);
        return;
    }
    const List& list = (*l.lists)[size_t(s.list)];
    const int lists = int(l.lists->size()), top = 152, high = 40, mid = top + high / 2;
    c.Round(in, top, w - 48, high, 6, kMain);
    c.Text(small, x + w / 2, top + 7, Fit(small, list.name, w - 220), kWhite, 1);
    c.Text(small, right - 34, top + 7, Format("%d", int(list.cars.size())), kWhite, 2);
    if (lists > 1 && !s.ready)
        for (int i = 0; i < 12; i++) c.Box(in + 10 + i, mid - i, 1, 2 * i + 1, kWhite), c.Box(right - 11 - i, mid - i, 1, 2 * i + 1, kWhite);
    constexpr int kShown = 7, kStep = 38, kTop = 200;
    const int count = int(list.cars.size()), first = std::clamp(s.car - kShown / 2, 0, std::max(0, count - kShown));
    for (int i = 0; i < kShown && first + i < count; i++) {
        const Car& car = list.cars[size_t(first + i)];
        const int y = kTop + i * kStep;
        const bool on = first + i == s.car;
        Row(c, in, y, w - 48 - 10, kStep - 4, on, false);
        const std::string hp = car.dead ? "Will not start" : Hp(car.power);
        c.Text(small, in + 12, y + 4, Fit(small, car.name, w - 48 - 10 - 40 - Canvas::Width(small, hp)), car.dead ? Grey(110) : on ? Grey(255) : kText);
        c.Text(small, right - 22, y + 4, hp, car.dead ? kBad : kDim, 2);
    }
    if (count > kShown) { // where the list stands
        const int track = kShown * kStep - 4, bar = std::max(24, track * kShown / count);
        c.Box(right - 5, kTop, 5, track, Grey(40)), c.Box(right - 5, kTop + (track - bar) * first / (count - kShown), 5, bar, kMain);
    }
    const Car& car = list.cars[size_t(s.car)];
    c.Text(Canvas::Width(medium, car.name) > w - 48 ? small : medium, in, 474, Fit(small, car.name, w - 48), kText);
    c.Text(small, in, 520, Hp(car.power) + "    " + gt2::WeightText(car.kg) + "    " + kDrives[std::clamp(car.drive, 0, 4)] + (car.power > 0 ? "    " + Format("%.1f ", gt2::LoadShown(car.kg, car.power)) + gt2::WeightWord() + "/" + gt2::PowerWordUp() : std::string()), kDim);
    c.Text(small, in, 552, Key(s.keyboard, "Y") + (s.keyboard ? "  " : " ") + (s.manual ? "Manual gearbox" : "Automatic gearbox"), kDim);
    c.Text(small, right, 552, list.lent ? "Free, this race only" : "Your own car", list.lent ? kGood : kDim, 2);
    if (s.ready) {
        c.Round(in, 592, w - 48, 44, 22, kMain);
        c.Text(medium, x + w / 2, 594, "READY", kWhite, 1);
    } else c.Text(medium, x + w / 2, 594, car.dead ? std::string("Choose another car") : Key(s.keyboard, "A") + (s.keyboard ? ": take this car" : " Take this car"), car.dead ? kDim : kText, 1);
}
} // namespace

std::vector<uint32_t> Draw(const Lobby& l) {
    Canvas c;
    Header(c, "2 Players", "Any car, just for fun", -1);
    for (int p = 0; p < 2; p++) Half(c, l, p);
    sonyPad = l.sides[0].sony;
    Footer(c, "{S} Garage or make     {D} Car     {A} Join, take the car     {X} Back");
    return std::move(c.px);
}

std::vector<uint32_t> Draw(const Setup& s) {
    Canvas c;
    sonyPad = s.sony;
    Header(c, "2 Players", "The race", -1);
    const std::string values[] = {"", s.course.ring ? std::to_string(s.laps) : "1", kBoosts[std::clamp(s.boost, 0, 2)], ""};
    constexpr const char* kNames[] = {"Course", "Laps", "Help for the slower", "START"};
    constexpr int kTop[] = {96, 246, 346, 470}, kHigh[] = {130, 80, 80, 84};
    for (int row = 0; row < kRows; row++) {
        const bool on = row == s.row;
        const int y = kTop[row], h = kHigh[row];
        c.Round(40, y, 560, h, 14, kText), c.Round(43, y + 3, 554, h - 6, 11, on ? kCell : kPanel);
        if (row == kRowStart) {
            c.Text(large, 320, y + (h - large.height) / 2, kNames[row], on ? Grey(255) : kText, 1);
            continue;
        }
        const bool wide = row == kRowCourse;
        c.Text(small, 64, wide ? y + 14 : y + 27, kNames[row], kDim);
        if (wide) {
            c.Text(small, 576, y + 14, Format("%d of %d", s.number + 1, s.courses), kDim, 2);
            c.Text(Canvas::Width(medium, s.course.course) > 440 ? small : medium, 320, y + 66, Fit(small, s.course.course, 440), Grey(255), 1);
        } else c.Text(medium, 480, y + 20, values[row], Grey(255), 1);
        if (on) {
            const int mid = wide ? y + 86 : y + h / 2, a = wide ? 70 : 396, b = wide ? 570 : 564;
            for (int i = 0; i < 12; i++) c.Box(a + i, mid - i, 1, 2 * i + 1, kMain), c.Box(b - i, mid - i, 1, 2 * i + 1, kMain);
        }
    }
    if (!s.problem.empty()) c.Text(small, 320, 580, Fit(small, s.problem, 560), kBad, 1);
    else {
        static constexpr const char* kHelp[] = {"Everybody drives for themselves.", "The car behind gets a little more power until it catches up.", "The car behind gets a lot more power until it catches up."};
        c.Text(small, 320, 580, s.row == kRowCourse ? "Left and right change the course." : s.row == kRowLaps ? "How many laps you race. On a road from A to B there is one." : s.row == kRowBoost ? kHelp[std::clamp(s.boost, 0, 2)] : "Starts the race for both players.", kDim, 1);
    }
    Panel(c, 630, 96, 610, 540);
    DrawCourse(c, s.course, 680, 140, 510, 370);
    c.Text(small, 660, 588, Format("One lap %.2f km", s.course.lapKm), kDim);
    c.Text(small, 1210, 588, Format("Race %.1f km", s.course.lapKm * (s.course.ring ? s.laps : 1)), kDim, 2);
    Footer(c, "{D} Choose     {A} Start     {X} Back to the cars");
    return std::move(c.px);
}

std::vector<uint32_t> Draw(const Result& r) {
    Canvas c;
    sonyPad = r.sony;
    Header(c, "2 Players", Fit(small, r.course, 420) + Format(", %d lap%s", r.laps, r.laps == 1 ? "" : "s"), -1);
    c.Text(large, 640, 84, !r.finished ? "RACE STOPPED" : r.winner < 0 ? "A DRAW" : r.winner ? "PLAYER 2 WINS" : "PLAYER 1 WINS", Grey(255), 1);
    for (int p = 0; p < 2; p++) {
        const size_t i = size_t(p);
        const int x = p ? 650 : 40, in = x + 24, right = x + 566;
        const bool won = r.finished && r.winner == p;
        Panel(c, x, 160, 590, 356, won);
        c.Text(medium, in, 174, p ? "PLAYER 2" : "PLAYER 1", won ? kMain : kText);
        c.Text(small, in, 218, Fit(small, r.cars[i], 540), kDim);
        c.Text(small, right, 182, Format("%d win%s", r.wins[i], r.wins[i] == 1 ? "" : "s"), kText, 2);
        const auto line = [&](int y, const char* name, const std::string& value, uint32_t ink) { c.Text(small, in, y + 8, name, kDim), c.Text(medium, right, y, value, ink, 2); };
        line(256, "Total", Time(r.total[i]), kText);
        const bool faster = r.best[i] > 0 && (r.best[1 - i] <= 0 || r.best[i] < r.best[1 - i]);
        line(300, "Best lap", Time(r.best[i]), faster ? kGood : kText);
        const int gap = r.total[i] - r.total[1 - i];
        line(344, "Behind", r.finished && r.winner == 1 - p && r.total[0] > 0 && r.total[1] > 0 ? Format("%d.%03d s", gap / 1000, gap % 1000) : std::string("-"), kText);
        const int count = int(r.times[i].size()), first = std::max(0, count - 6); // the last laps, two columns of three
        for (int k = first; k < count; k++) {
            const int at = k - first, lx = in + (at / 3) * 280, ly = 400 + at % 3 * 34;
            c.Text(small, lx, ly, Format("Lap %d", k + 1 + std::max(0, r.laps - count)), kDim), c.Text(small, lx + 250, ly, Time(r.times[i][size_t(k)]), kText, 2);
        }
    }
    for (int i = 0; i < 4; i++) Pill(c, 40 + i * 303, 560, 291, 54, kAfter[i], i == r.row);
    Footer(c, "{S} Choose     {A} Go");
    return std::move(c.px);
}
} // namespace gt2game::duo
