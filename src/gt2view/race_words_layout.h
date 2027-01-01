#pragma once
// Where the words of the race HUD stand (race_words.h), from the same inputs as the original's routines in hud.cpp.
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

#include "gt2formats/hud_assets.h"
#include "gt2view/hud.h"
#include "gt2view/race_words.h"

namespace gt2view::words {
using W = RaceWords;
constexpr double kMargin = 13, kPad = 4.6, kWide = 92; // from the side of the screen, inside a plate, the plates of the times

inline std::string TimeOf(int32_t ms) { return ms < 0 || uint32_t(ms) >= 359999999u ? std::string("--:--.---") : gt2::FormatRaceTime(uint32_t(ms)); }
inline std::string SpeedOf(int readout, bool metric) {
    return std::to_string(int(std::lround(std::max(readout, 0) * (metric ? 1.609344 : 1.0) / 100))) + (metric ? " km/h" : " mph");
}
inline bool Race(int mode) { return mode == 0 || mode == 2 || mode == 4 || mode == 0xB; }

// One line of a plate: a name at the left, a figure at the right. `small`: the figure is no larger than the name.
struct Row { std::string name, figure; W::Rgb ink = W::kDark; bool small = false; std::optional<W::Rgb> dot = {}; };

// Rows on a plate at the edge of the screen, its top at `y`. Returns its foot.
inline double Table(W& w, double y, const std::vector<Row>& rows, W::Rgb fill, W::Rgb shadow, double least = kWide) {
    if (rows.empty()) return y;
    constexpr double tall = 9.2, low = 6.6;
    double wide = least, high = 2 * W::kBorder + 1.9;
    for (const Row& r : rows) {
        const double name = w.Width(W::kName, r.name), figure = w.Width(r.small ? W::kName : W::kFigure, r.figure, true);
        wide = std::max(wide, name + (r.dot ? 7 : 0) + figure + (name > 0 && figure > 0 ? 5 : 0) + 2 * kPad);
        high += r.small ? low : tall;
    }
    const double x = w.edge == W::kRight ? 320 - kMargin - 2 - wide : kMargin;
    w.Plate(x, y, wide, high, fill, shadow);
    double line = y + W::kBorder + .3;
    for (const Row& r : rows) {
        line += r.small ? low : tall;
        const double lean = (y + high / 2 - line) * W::kLean, base = line - (r.small ? .6 : 1.1); // the line the letters stand on
        double at = x + kPad + lean;
        if (r.dot) w.Dot(at + 2.4, base - 2.8, 4.4, *r.dot), at += 7;
        w.Text(W::kName, at, base - (r.small ? 0 : .5), r.name, r.ink);
        w.Text(r.small ? W::kName : W::kFigure, x + wide - kPad + lean, base, r.figure, r.ink, 2, true);
    }
    return y + high;
}

// A large figure on a plate of its own. Returns the width of the plate.
constexpr double kTag = 29;
inline double Tag(W& w, double x, double y, const char* name, const std::string& figure, const std::string& of, W::Rgb ink, W::Rgb shadow) {
    const std::string said = W::Said(name);
    const double large = w.Width(W::kPlace, figure), small = of.empty() ? 0 : w.Width(W::kMessage, of) + .6;
    const double wide = std::max({large + small, w.Width(W::kName, said), 28.}) + 2 * kPad, middle = y + kTag / 2, line = y + 25, top = y + 8;
    w.Plate(x, y, wide, kTag, W::kWhite, shadow);
    w.Text(W::kName, x + kPad + (middle - top) * W::kLean, top, said, W::kDark);
    const double at = x + (wide - large - small) / 2 + (middle - line) * W::kLean;
    w.Text(W::kPlace, at, line, figure, ink);
    if (!of.empty()) w.Text(W::kMessage, at + large + .6, line, of, W::kDark);
    return wide;
}

// The place, the lap and the times at the left, from `y` down. Returns where the next thing may begin.
inline double Lap(W& w, const HudFrame& f, double y) {
    const int mode = f.gameMode, count = int(f.laps.size());
    const bool place = Race(mode), counter = place || mode == 1 || mode == 6 || mode == 10;
    const int32_t sub = (f.subFrame & 0xF) * 1000 / 900;
    w.edge = W::kLeft;
    if (counter) {
        const int laps = std::max(1, f.lapCount), lap = std::max(f.lap, 1);
        double x = kMargin;
        if (place) { // the place, and out of how many
            const int cars = int(f.mapCars.size());
            x += Tag(w, x, y, "Position", std::to_string(std::max(f.position, 1)), cars > 1 && cars >= f.position ? "/" + std::to_string(cars) : "", W::kRed, W::kRed) + 4;
        }
        Tag(w, x, y, "Lap", std::to_string(place ? std::min(lap, laps) : std::min(lap, 999)), place ? "/" + std::to_string(laps) : "", W::kDark, W::kBlue);
        y += kTag + 4.6;
    }
    std::vector<Row> rows;
    if (place) rows.push_back({W::Said("Total Time"), TimeOf(f.finished ? f.totalMs : f.totalMs + sub)});
    if (!f.finished) rows.push_back({W::Said("Lap Time"), TimeOf(f.lapMs + sub)});
    const int first = std::max(f.resultsLapNumber - count, 0); // the number of the first lap in the list, less one
    const auto lapRow = [&](int i) { rows.push_back({W::Said("Lap") + " " + std::to_string(first + i + 1), TimeOf(f.laps[size_t(i)]), W::kGrey}); };
    if (f.replay) { // the whole time of the lap that is shown
        const int shown = f.lap < 1 || (mode == 3 && f.licenseType == 5) ? 1 : f.lap, index = shown - 1 - (f.resultsLapNumber - count);
        if (index >= 0 && index < count) lapRow(index);
    } else {
        const int history = mode == 1 || (mode >= 6 && mode <= 10) ? 6 : 3;
        for (int i = count - 1, left = history - (f.finished ? 0 : 1); i >= 0 && left > 0; i--, left--) lapRow(i); // the latest first
    }
    return Table(w, y, rows, W::kWhite, W::kTeal) + 4.6;
}

// The records at the right.
inline void Records(W& w, const HudFrame& f, double y) {
    if (f.gameMode == 0) return;
    w.edge = W::kRight;
    std::vector<Row> rows;
    const auto record = [&](const char* name, int32_t ms, int speed) {
        rows.push_back({W::Said(name), TimeOf(ms)});
        if (ms >= 0 && speed > 0) rows.push_back({"", SpeedOf(speed, f.metric), W::kGrey, true});
    };
    const int32_t machine = f.machineRecord == 0xFFFFFFFFu ? -1 : int32_t(f.machineRecord);
    if (f.gameMode == 3) {
        record("Record", f.licenseRecordMs, f.licenseRecordSpeed);
        constexpr W::Rgb medals[] = {W::kGold, W::kSilver, W::kBronze};
        for (size_t m = 0; m < 3; m++) if (f.medalMs[m] >= 0) rows.push_back({"", TimeOf(f.medalMs[m]), W::kDark, false, medals[m]});
    } else if (f.gameMode == 9) rows.push_back({W::Said("Record"), machine < 0 ? "--" : SpeedOf(machine, f.metric), W::kDark, true});
    else if (f.gameMode == 7 || f.gameMode == 8) record("Record", machine, 0);
    else record("Record", f.recordMs, f.recordSpeed), record("Best Lap", f.bestLapMs, f.bestLapSpeed);
    Table(w, y, rows, W::kWhite, W::kViolet);
}

struct Line { W::Size size; std::string text; W::Rgb ink; bool steady = false; };
// Lines on a plate around `x`, its top at `y`; `open` < 1 while it closes. Returns its height.
inline double Note(W& w, double x, double y, std::initializer_list<Line> lines, W::Rgb fill, W::Rgb shadow = W::kDark, double open = 1) {
    double wide = 0, high = 2 * W::kBorder + 1.6;
    for (const Line& l : lines) if (!l.text.empty()) wide = std::max(wide, w.Width(l.size, l.text, l.steady)), high += W::kCap[l.size] + 2.6;
    if (wide == 0) return 0;
    wide += 12;
    w.edge = W::kCentre, w.open = std::clamp(open, 0.02, 1.0), w.openAt = y + high / 2;
    w.Sheet(x - wide / 2, y, wide, high, fill, shadow);
    double at = y + W::kBorder + 2.1;
    for (const Line& l : lines) if (!l.text.empty()) {
        at += W::kCap[l.size];
        w.Text(l.size, x + (y + high / 2 - at) * W::kLean, at, l.text, l.ink, 1, l.steady);
        at += 2.6;
    }
    w.open = 1;
    return high;
}

inline std::string Difference(uint32_t a, uint32_t b) { // this split and the one it is measured by
    if (b == 0xFFFFFFFFu) return "";
    const uint32_t d = a > b ? a - b : b - a;
    char text[16];
    std::snprintf(text, sizeof text, "%u.%03u", d / 1000, d % 1000);
    return (a == b ? "±" : a < b ? "-" : "+") + (d < 60000 ? std::string(text) : gt2::FormatRaceTime(d));
}

inline void Messages(W& w, const HudFrame& f, double x, double y) {
    const auto shut = [](int timer) { return timer < 12 ? timer / 12. : 1.; };
    double at = y - 17;
    if (f.splitTimer > 0 && f.splitA != 0xFFFFFFFFu) {
        const bool even = f.splitB == 0xFFFFFFFFu || f.splitA == f.splitB, dark = f.timeInvalid || even;
        const W::Rgb fill = f.timeInvalid ? W::kYellow : even ? W::kWhite : f.splitB < f.splitA ? W::kGreen : W::kRed;
        at += Note(w, x, at, {{W::kMessage, Difference(f.splitB, f.splitA), dark ? W::kDark : W::kWhite, true}}, fill, W::kDark, shut(f.splitTimer)) + 4;
    }
    if (f.captionTimer > 0) {
        at += Note(w, x, at, {{W::kName, W::Said(f.caption), W::kDark}, {W::kMessage, TimeOf(f.captionMs), f.timeInvalid ? W::kRed : W::kDark, true}, {W::kName, f.timeInvalid ? W::Said("Time Invalid !") : "", W::kRed}},
                   W::kWhite, f.timeInvalid ? W::kRed : W::kTeal, shut(f.captionTimer)) + 4;
    }
    if (f.crashTimer > 0) Note(w, x, std::max(at, y + 18), {{W::kMessage, W::Said(f.crashKind == 2 ? "Out of Course" : "Crash !"), W::kWhite}}, W::kRed, W::kDark, shut(f.crashTimer));
    if (f.raceFinished) Note(w, x, y - 42, {{W::kMessage, W::Said("Finish"), W::kDark}}, W::kWhite, W::kRed);
}

inline void Warning(W& w, const HudFrame& f, const std::string& text, double x, double y) {
    if (f.wheelDirectionBlocked) Note(w, x, y - 9, {{W::kName, W::Said("Stop the car to change gear"), W::kDark}}, W::kYellow);
    else if (!text.empty()) Note(w, x, y - 9, {{W::kMessage, W::Said(text), W::kWhite}}, W::kRed);
}

inline void Start(W& w, const HudFrame& f, double y) {
    const int c = f.startTimer;
    if (c < 89) return;
    w.edge = W::kCentre;
    const double line = y + W::kCap[W::kHuge] / 2;
    if (c >= 241) {
        const int digit = (c - 240) / 60;
        if (digit < 3) w.Shadowed(W::kHuge, 160, line, std::string(1, char('1' + digit)), W::kWhite, W::kRed, 2.4, 1);
        return;
    }
    w.open = c < 101 ? std::max(.02, (c - 88) / 13.) : 1, w.openAt = y;
    w.Shadowed(W::kHuge, 160, line, W::Said(f.replay ? "REPLAY" : "START"), W::kWhite, W::kRed, 2.4, 1);
    w.open = 1;
}

// "Replay" and the car that is followed.
inline void Replay(W& w, const HudFrame& f, double y) {
    w.edge = W::kLeft;
    Table(w, y, {{W::Said("Replay"), "", W::kYellow, true}, {f.carName, "", W::kWhite, true}}, W::kDark, W::kViolet, 40);
}

// What the driver does with the wheel and the pedals: `x` is the middle, `y` the top.
inline void Inputs(W& w, const HudFrame& f, double x, double y) {
    w.edge = W::kCentre;
    const struct { const char* name; double amount; W::Rgb ink; } rows[] = {{"Steering", -std::clamp(f.steerInput, -100, 100) / 100., W::kBlue}, {"Throttle", f.throttle / 4096., W::kGreen}, {"Brake", f.brake / 4096., W::kRed}, {"Handbrake", f.handbrake / 4096., W::kYellow}};
    double names = 0;
    for (const auto& r : rows) names = std::max(names, w.Width(W::kName, W::Said(r.name)));
    constexpr double bar = 46, step = 7.4, high = 3.8, tall = 4 * step + 5;
    const double wide = names + bar + 4 + 2 * kPad, left = x - wide / 2, b = left + kPad + names + 4;
    w.Plate(left, y, wide, tall, W::kWhite, W::kBlue);
    double line = y + 8.2;
    for (const auto& r : rows) {
        const double lean = (y + tall / 2 - line + high / 2) * W::kLean;
        w.Text(W::kName, left + kPad + lean, line, W::Said(r.name), W::kDark);
        w.Slab(b + lean, line - high, bar, high, W::kPale);
        const bool steer = &r == rows;
        const double a = std::clamp(r.amount, -1., 1.), from = steer ? b + bar / 2 + std::min(a, 0.) * bar / 2 : b, size = steer ? std::abs(a) * bar / 2 : std::max(a, 0.) * bar;
        if (size > .2) w.Slab(from + lean, line - high, size, high, r.ink);
        if (steer) w.Slab(b + bar / 2 - .4 + lean, line - high - .8, .8, high + 1.6, W::kDark);
        line += step;
    }
}

// The degrees beside the tyres (tyre_gauge.h), for a panel around `x`, `y`.
inline void TyreFigures(W& w, const std::array<TyreState, 4>& tyres, W::Edge edge, double x, double y) {
    using namespace tyre_gauge;
    w.edge = edge;
    for (size_t i = 0; i < 4; i++) {
        const double away = 1.2 + kW + 2 * kEdge + 1.6, middle = y + (i & 2 ? 1 : -1) * (1 + kH / 2 + kEdge);
        w.Text(W::kTyre, i & 1 ? x + away : x - away, middle + W::kCap[W::kTyre] / 2, std::to_string(std::clamp(gt2::DisplayHeat(tyres[i].degrees), 0, 999)), W::kWhite, i & 1 ? 0 : 2);
    }
}
} // namespace gt2view::words
