#include "units_page.h"
#include "page_canvas.h"

#include <map>
#include <string_view>

namespace gt2game {
namespace {
#include "settings_words.inl"
struct UnitRow { const char *name, *about; std::array<const char*, 4> units; int count; };
constexpr UnitRow kUnitRows[UnitsPage::kRows] = {
    {"Speed", "The gauges and every page", {"km/h", "mph"}, 2},
    {"Power", "The shops, the dyno, the races", {"hp", "PS", "kW"}, 3},
    {"Torque", "The shops and the dyno", {"Nm", "lb-ft"}, 2},
    {"Weight", "Of the cars", {"kg", "lb"}, 2},
    {"Boost", "The gauge, the dyno, the turbo kits", {"bar", "psi"}, 2},
    {"Temperature", "Coolant, tyres, exhaust", {"°C", "°F"}, 2},
    {"Fuel consumption", "Beside the gauges", {"OFF", "l/100 km", "UK mpg", "US mpg"}, 4}};
} // namespace

int UnitsPage::Chosen(int row) const {
    return row == 0 ? !choice_.kmh : row == 1 ? int(choice_.power) - int(gt2::PowerUnits::kHp) : row == 2 ? int(choice_.footPounds) : row == 3 ? int(choice_.lb) : row == 4 ? int(choice_.psi) : row == 5 ? int(choice_.fahrenheit) : choice_.fuel;
}
void UnitsPage::Change(int by) {
    const int n = kUnitRows[row_].count, at = ((Chosen(row_) + by) % n + n) % n;
    if (row_ == 0) choice_.kmh = at == 0;
    else if (row_ == 1) choice_.power = gt2::PowerUnits(at + int(gt2::PowerUnits::kHp));
    else if (row_ == 2) choice_.footPounds = at == 1;
    else if (row_ == 3) choice_.lb = at == 1;
    else if (row_ == 4) choice_.psi = at == 1;
    else if (row_ == 5) choice_.fahrenheit = at == 1;
    else choice_.fuel = at;
}

std::vector<uint32_t> UnitsPage::Draw() const {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    constexpr int kX = 90, kW = Canvas::W - 2 * kX, kTop = 84, kRowH = 66, kGap = 8, kUnitsX = 540, kPill = 42;
    Header(c, "Units", "", -1);
    for (int r = 0; r < kRows; r++) {
        const UnitRow& row = kUnitRows[r];
        const int y = kTop + r * (kRowH + kGap);
        const bool on = r == row_;
        Panel(c, kX, y, kW, kRowH, on);
        c.Text(medium, kX + 28, y + 6, row.name, on ? kMain : kText), c.Text(small, kX + 28, y + 38, row.about, kDim);
        const int w = (kX + kW - 28 - kUnitsX) / row.count;
        for (int i = 0; i < row.count; i++) {
            const int x = kUnitsX + i * w;
            const bool chosen = i == Chosen(r);
            c.Round(x + 6, y + 12, w - 12, kPill, kPill / 2, chosen ? Mix(kBack, kMain, .34) : kBack), c.Round(x + 6, y + 12, w - 12, kPill, kPill / 2, chosen ? kMain : kMainDark, chosen ? 3 : 2);
            c.Text(small, x + w / 2, y + 12 + (kPill - small.height) / 2, row.units[size_t(i)], chosen ? kText : kDim, 1);
            if (chosen && on) c.cursor[0] = x + w - 30, c.cursor[1] = y + 46;
        }
    }
    // The same car in the units chosen.
    const int y = kTop + kRows * (kRowH + kGap) + 4;
    const auto was = std::tuple(gt2::powerUnits, gt2::pounds, gt2::footPounds, gt2::psi, gt2::fahrenheit);
    gt2::powerUnits = choice_.power, gt2::pounds = choice_.lb, gt2::footPounds = choice_.footPounds, gt2::psi = choice_.psi, gt2::fahrenheit = choice_.fahrenheit, gt2::ApplyPowerUnits();
    static constexpr const char* kFuel[] = {"", "9.5 l/100 km", "29.7 mpg", "24.8 mpg"};
    const std::string figures[] = {choice_.kmh ? "250 km/h" : "155 mph", std::to_string(gt2::DisplayPower(284)) + " " + gt2::PowerWord(), std::to_string(gt2::DisplayTorque(390)) + " " + gt2::TorqueWord(), gt2::WeightText(1540), gt2::psi ? "13.1 psi" : "0.9 bar", std::to_string(gt2::DisplayHeat(90)) + " " + gt2::HeatWord(), kFuel[std::clamp(choice_.fuel, 0, 3)]};
    std::tie(gt2::powerUnits, gt2::pounds, gt2::footPounds, gt2::psi, gt2::fahrenheit) = was, gt2::ApplyPowerUnits();
    c.Text(small, kX + 28, y + 2, "One car, for example", kDim);
    int x = kX + 300;
    for (const auto& f : figures) c.Text(small, x, y + 2, f, kMain), x += f.empty() ? 0 : Canvas::Width(small, f) + 26;
    // What the chosen unit is: the Game Menu's words, where mph stands first and the power begins with Auto.
    const int unit = Chosen(row_), at = row_ == 0 ? 1 - unit : row_ == 1 ? unit + 1 : unit;
    if (const auto* words = ValueWords(kUnitRows[row_].name); words && at >= 0 && size_t(at) < words->size()) {
        const std::string name = std::string(gt2::lang::Tr(kUnitRows[row_].units[size_t(unit)])) + ":";
        c.Text(small, kX + 28, y + 32, name, kMain), c.Text(small, kX + 36 + Canvas::Width(small, name), y + 32, (*words)[size_t(at)], kText);
    }
    Footer(c, "{U}choose     {S}change     {X}back");
    return std::move(c.px);
}
} // namespace gt2game
