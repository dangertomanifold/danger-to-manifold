#include "race_notes.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "page_canvas.h"

namespace gt2game {
std::vector<uint32_t> DrawRaceNotes(const std::string& car, const gt2::wear::Wear& before, const gt2::wear::Wear& after, const gt2::dyno::Parts& parts, double km, double clock, const std::vector<std::string>& notes, const gt2::chassis::Wear* chassisBefore, const gt2::chassis::Wear* chassis, const gt2::chassis::Kit* kit) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    Header(c, "Race", "After the race", -1);
    constexpr int kLeft = 160, kW = 960, kTop = 78, kBarsH = 352, kNotesTop = kTop + kBarsH + 14, kNotesH = 218;
    Panel(c, kLeft, kTop, kW, kBarsH);
    c.Text(medium, kLeft + 28, kTop + 12, car, kText);
    c.Text(small, kLeft + kW - 28, kTop + 18, Format("%.1f km raced, ", km) + Thousands(int(std::lround(clock))) + " km on the clock", kDim, 2);
    int y = kTop + 56;
    constexpr int kColumn = 452, kTopRow = kTop + 90; // two columns of parts
    for (int x : {kLeft + 28, kLeft + 28 + kColumn}) c.Text(small, x, y, "Part", kOrange), c.Text(small, x + 330, y, "Now", kOrange, 2), c.Text(small, x + 424, y, "Race", kOrange, 2);
    const int rows = 4 + !parts.diesel + (parts.Turbo() ? 1 : 0) + (chassis ? 4 + (kit ? std::popcount(kit->has) : 0) : 0), half = (rows + 1) / 2, step = std::min(42, 258 / half);
    int row = 0;
    const auto bar = [&](const char* what, double was, double worn) {
        constexpr int kBarW = 90;
        const int x = kLeft + 28 + row / half * kColumn, at = kTopRow + row % half * step, bar = x + 180;
        const double left = std::clamp(1 - worn, 0.0, 1.0) * 100, change = (was - worn) * 100;
        const uint32_t colour = left >= 60 ? kGood : left >= 30 ? kWarn : kBad;
        c.Text(small, x, at, what, kText);
        c.Box(bar, at + 9, kBarW, 10, kCell), c.Box(bar, at + 9, int(kBarW * left / 100), 10, colour);
        if (change < 0) c.Box(bar + int(kBarW * left / 100), at + 9, std::max(2, int(-change * kBarW / 100)), 10, kBad); // what this race took
        c.Text(small, x + 330, at, std::to_string(int(left + 1e-6)) + "%", colour, 2);
        c.Text(small, x + 424, at, change > .05 ? "mended" : change < -.05 ? Format("-%.1f%%", -change) : "-", change > .05 ? kGood : change < -5 ? kBad : change < -2 ? kWarn : kDim, 2);
        row++;
    };
    if (!parts.diesel) bar("Ignition coils", before.coils, after.coils);
    bar(parts.carburettor ? "Carburettor jets" : "Injectors", before.injectors, after.injectors);
    bar("Engine", before.engine, after.engine);
    if (parts.Turbo()) bar("Turbo", before.turbo, after.turbo);
    bar("Clutch", before.clutch, after.clutch), bar("Oil", before.oil, after.oil);
    if (chassis && chassisBefore) bar(chassis->old ? "Old front tyres" : "Front tyres", chassisBefore->front, chassis->front), bar(chassis->old ? "Old rear tyres" : "Rear tyres", chassisBefore->rear, chassis->rear), bar("Brake pads", chassisBefore->pads, chassis->pads), bar("Brake discs", chassisBefore->discs, chassis->discs);
    for (int i = 0; chassis && chassisBefore && kit && i < gt2::chassis::kMore; i++)
        if (kit->Has(i)) bar(gt2::chassis::MoreName(i, kit->diesel), chassisBefore->more[size_t(i)], chassis->more[size_t(i)]);
    Panel(c, kLeft, kNotesTop, kW, kNotesH);
    y = kNotesTop + 10;
    if (notes.empty()) c.Text(small, kLeft + 28, y, "Nothing to repair.", kGood);
    for (size_t i = 0; i < notes.size() && i < 6; i++, y += 33) {
        const bool fault = notes[i].starts_with("NEW FAULT");
        c.Box(kLeft + 28, y + 10, 8, 8, fault ? kBad : kOrange);
        c.Text(small, kLeft + 50, y, notes[i], fault ? kBad : kText);
    }
    Footer(c, "{A}next");
    return std::move(c.px);
}
} // namespace gt2game
