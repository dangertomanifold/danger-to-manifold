#include "driver_choice.h"
#include "game/career/bspec.h"
#include "gt2formats/car_params.h"
#include "gt2formats/units.h"
#include "page_canvas.h"

namespace gt2game {
std::vector<uint32_t> DrawDriverChoice(const std::string& about, RaceDriver driver, const std::vector<std::string>& refusal) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    Header(c, "Race", "", -1);
    c.Text(medium, Canvas::W / 2, 150, "Who drives this race?", kText, 1);
    constexpr int kW = 370, kH = 220, kY = 240, kGap = 30, kLeft = (Canvas::W - 3 * kW - 2 * kGap) / 2;
    const auto tile = [&](int i, const char* title, const char* who, const std::string& a, const char* b) {
        const int x = kLeft + i * (kW + kGap), middle = x + kW / 2;
        const bool on = int(driver) == i;
        Panel(c, x, kY, kW, kH, on);
        if (on) c.cursor[0] = x + kW - 40, c.cursor[1] = kY + kH - 44;
        c.Text(medium, middle, kY + 26, title, on ? kMain : kDim, 1);
        c.Text(small, middle, kY + 84, who, on ? kText : kDim, 1);
        c.Text(small, middle, kY + 126, a, kDim, 1);
        c.Text(small, middle, kY + 154, b, kDim, 1);
    };
    tile(0, "A-SPEC", "You drive", "Your driver can take over", "at any time with {View}");
    tile(1, "B-SPEC", "Your driver races", about, "{U}time, {View} takes over");
    tile(2, "B-SPEC DRIFT", "Your driver goes sideways", "For the show: no pace, no experience", "{U}time, {View} takes over");
    if (!refusal.empty()) {
        const int height = 24 + 34 * int(refusal.size());
        Panel(c, kLeft, 500, Canvas::W - 2 * kLeft, height);
        for (size_t i = 0; i < refusal.size(); i++) c.Text(small, Canvas::W / 2, 500 + 16 + 34 * int(i), refusal[i], i ? kText : kBad, 1);
    }
    Footer(c, "{S}choose     {A}start     {Y}driver profile     {X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawFuel(const FuelQuestion& q, bool fill) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    constexpr int kMiddle = Canvas::W / 2, kW = 440, kH = 190, kY = 390, kGap = 40, kLeft = (Canvas::W - 2 * kW - kGap) / 2, kBar = 2 * kW + kGap;
    Header(c, "Race", "Fuel", -1);
    c.Text(medium, kMiddle, 100, "The fuel may not last", kText, 1);
    std::string name = q.car;
    while (!name.empty() && Canvas::Width(small, name) > kBar) name.pop_back();
    c.Text(small, kMiddle, 160, name, kDim, 1);
    // The tank, with a mark at what the race takes.
    constexpr int kTop = 240, kThick = 34;
    const auto at = [&](double litres) { return int(kBar * std::clamp(litres / q.capacity, 0.0, 1.0)); };
    c.Text(small, kLeft, kTop - 34, "In the tank  " + Format("%.0f l", std::floor(q.litres)), q.litres < q.need / 2 ? kBad : kMain);
    c.Text(small, kLeft + kBar, kTop - 34, "Full  " + Format("%.0f l", q.capacity), kDim, 2);
    c.Box(kLeft, kTop, kBar, kThick, kLine);
    c.Box(kLeft, kTop, at(q.litres), kThick, q.litres < q.need / 2 ? kBad : kMain);
    const std::string takes = (q.open ? "This course takes up to " : "The race takes up to ") + Format("%.0f l", std::ceil(q.need)) + Format(q.laps == 1 ? " for %d lap" : " for %d laps", q.laps);
    if (q.need <= q.capacity) {
        const int x = kLeft + at(q.need), half = Canvas::Width(small, takes) / 2;
        c.Box(x - 2, kTop - 6, 4, kThick + 12, kText);
        c.Text(small, std::clamp(x, kLeft + half, kLeft + kBar - half), kTop + kThick + 14, takes, kText, 1);
    } else c.Text(small, kMiddle, kTop + kThick + 14, takes + (q.pits ? ", more than a tank: refuel in the pits" : ""), kText, 1);
    const auto tile = [&](int i, const char* title, const std::string& a, const std::string& b) {
        const int x = kLeft + i * (kW + kGap), middle = x + kW / 2;
        const bool on = fill == (i == 0);
        Panel(c, x, kY, kW, kH, on);
        if (on) c.cursor[0] = x + kW - 40, c.cursor[1] = kY + kH - 44;
        c.Text(medium, middle, kY + 26, title, on ? kMain : kDim, 1);
        c.Text(small, middle, kY + 92, a, on ? kText : kDim, 1);
        c.Text(small, middle, kY + 124, b, kDim, 1);
    };
    tile(0, "FILL UP", Format("%.0f l more", q.capacity - q.litres), "$" + std::to_string(q.price));
    tile(1, "DRIVE ON", q.open ? "Go with what is in the tank" : "Race with what is in the tank", q.pits ? "Refuel in the pits before it runs dry" : q.open ? "Run dry and the run is over" : "Run dry and the race is over");
    Footer(c, "{S}choose     {A}start     {X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawPowerCap(const std::string& car, int power, int limit, gt2::PowerCapEcu ecu) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const bool open = ecu == gt2::PowerCapEcu::kOpen;
    const std::string unit = gt2::DisplayPowerText(" hp"), most = std::to_string(gt2::DisplayPower(limit)) + unit;
    constexpr int kMiddle = Canvas::W / 2, kW = 760, kLeft = kMiddle - kW / 2;
    Header(c, "Race", "Power limit", -1);
    c.Text(medium, kMiddle, 130, "Too much power for this race", kText, 1);
    Panel(c, kLeft, 210, kW, 170);
    const auto figure = [&](int x, const std::string& what, const std::string& value, uint32_t colour) {
        c.Text(small, x, 236, what, kDim, 1);
        c.Text(medium, x, 280, value, colour, 1);
    };
    figure(kLeft + kW / 4, "Your car", std::to_string(gt2::DisplayPower(power)) + unit, kBad);
    figure(kLeft + kW * 3 / 4, "The limit", most, kGood);
    std::string name = car;
    while (!name.empty() && Canvas::Width(small, name) > kW - 40) name.pop_back();
    c.Text(small, kMiddle, 340, name, kDim, 1);
    if (open) {
        c.Text(medium, kMiddle, 420, "Limit the engine to " + most + "?", kMain, 1);
        c.Text(small, kMiddle, 486, "The ECU holds the power down for this event only.", kText, 1);
        c.Text(small, kMiddle, 516, "Your parts and your tune stay as they are.", kText, 1);
        Footer(c, "{A}limit and race     {X}back");
    } else {
        c.Text(medium, kMiddle, 420, "This car cannot be limited", kMain, 1);
        const bool none = ecu == gt2::PowerCapEcu::kNone;
        c.Text(small, kMiddle, 486, none ? "This engine has no ECU that could hold the power down." : "Only an aftermarket ECU can hold the power down.", kText, 1);
        c.Text(small, kMiddle, 516, none ? "Take off some power parts, or choose another car." : "The Tuning Shop sells one. Or take off some power parts.", kText, 1);
        Footer(c, "{X}back");
    }
    return std::move(c.px);
}

std::vector<uint32_t> DrawNoStart(const std::string& car) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    constexpr int kMiddle = Canvas::W / 2, kW = 760, kLeft = kMiddle - kW / 2;
    Header(c, "Race", "Engine dead", -1);
    Panel(c, kLeft, 210, kW, 150);
    c.Text(medium, kMiddle, 236, "It does not start", kBad, 1);
    std::string name = car;
    while (!name.empty() && Canvas::Width(small, name) > kW - 40) name.pop_back();
    c.Text(small, kMiddle, 300, name, kDim, 1);
    c.Text(medium, kMiddle, 410, "Take it to the Workshop", kMain, 1);
    c.Text(small, kMiddle, 476, "The engine has to be rebuilt or replaced before this car can move again.", kText, 1);
    Footer(c, "{X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawDriverProfile(const gt2::career::bspec::Driver& driver, const std::function<std::string(uint32_t)>& carName) {
    using namespace page;
    namespace bspec = gt2::career::bspec;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const auto fit = [&](std::string s, int width) {
        s = gt2::lang::Tr(s);
        if (Canvas::Width(small, s) <= width) return s;
        while (!s.empty() && (Canvas::Width(small, s + "...") > width || (uint8_t(s.back()) & 0x80))) s.pop_back();
        return s + "...";
    };
    const auto bar = [&](int x, int y, int w, double part) { c.Box(x, y, w, 6, kLine), c.Box(x, y, int(w * std::clamp(part, 0.0, 1.0)), 6, kMain); };
    Header(c, "B-Spec", "Your driver", -1);

    // The level and what is left to the next one.
    constexpr int kLeft = 40, kLeftW = 340, kRight = 420, kRightW = 820, kTop = 80, kBottom = 648;
    Panel(c, kLeft, kTop, kLeftW, kBottom - kTop);
    const int level = bspec::LevelAt(driver.km);
    const double from = bspec::LevelKm(level), to = level < 50 ? bspec::LevelKm(level + 1) : from;
    const double part = to > from ? std::clamp((driver.km - from) / (to - from), 0.0, 1.0) : 1;
    const int middle = kLeft + kLeftW / 2;
    c.Arc(middle, 206, 82, 94, -180, 180, kLine);
    c.Arc(middle, 206, 82, 94, -180, -180 + 360 * part, kMain);
    c.Text(small, middle, 164, "Level", kDim, 1);
    c.Text(medium, middle, 190, std::to_string(level), kText, 1);
    c.Text(small, middle, 224, "of 50", kDim, 1);
    c.Text(small, middle, 316, level < 50 ? Format("%.1f km to level %d", std::max(0.1, to - driver.km), level + 1) : "The top level", kMain, 1);
    int y = 372;
    const auto figure = [&](const char* what, const std::string& value) {
        c.Text(small, kLeft + 20, y, what, kDim), c.Text(small, kLeft + kLeftW - 20, y, value, kText, 2);
        y += 32;
    };
    figure("Races", std::to_string(driver.races));
    figure("Wins", driver.races ? Format("%d  (%d%%)", driver.wins, driver.wins * 100 / driver.races) : "0");
    figure("Distance", Format("%.1f km", driver.km));
    figure("Courses known", std::to_string(driver.courses.size()));
    figure("Cars known", std::to_string(driver.cars.size()));
    c.Text(small, kLeft + 20, 562, "Pace: half experience,", kDim);
    c.Text(small, kLeft + 20, 588, "30% the course, 20% the car.", kDim);

    // The courses and the cars, the best known first.
    constexpr int kColumn = (kRightW - 20) / 2, kRows = 6, kRow = 44, kList = kTop + 46;
    const auto column = [&](int x, const char* title, std::vector<std::pair<std::string, double>> rows) { // name, 0..1
        Panel(c, x, kTop, kColumn, 46 + kRows * kRow + 6);
        c.Text(small, x + 16, kTop + 12, title, kMain);
        std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        if (int(rows.size()) > kRows) c.Text(small, x + kColumn - 16, kTop + 12, Format("best %d of %d", kRows, int(rows.size())), kDim, 2);
        for (int i = 0; i < std::min(kRows, int(rows.size())); i++) {
            const int at = kList + i * kRow;
            c.Text(small, x + 16, at, fit(rows[size_t(i)].first, kColumn - 100), kText);
            c.Text(small, x + kColumn - 16, at, Format("%d%%", int(rows[size_t(i)].second * 100)), kText, 2);
            bar(x + 16, at + 28, kColumn - 32, rows[size_t(i)].second);
        }
        if (rows.empty()) c.Text(small, x + 16, kList, "Nothing yet", kDim);
    };
    std::vector<std::pair<std::string, double>> courses, cars;
    for (const auto& [name, km] : driver.courses) courses.emplace_back(name, bspec::SkillOf(driver, name, 0).course);
    for (const auto& [id, km] : driver.cars) cars.emplace_back(carName(id), bspec::SkillOf(driver, "", id).car);
    column(kRight, "Courses", std::move(courses));
    column(kRight + kColumn + 20, "Cars", std::move(cars));

    // The last races, the newest first.
    constexpr int kRaces = kTop + 46 + kRows * kRow + 26;
    Panel(c, kRight, kRaces, kRightW, kBottom - kRaces);
    c.Text(small, kRight + 16, kRaces + 12, "Last races", kMain);
    c.Text(small, kRight + kRightW - 16, kRaces + 12, "Level", kDim, 2);
    y = kRaces + 44;
    for (size_t i = driver.log.size(); i-- > 0 && y + 28 <= kBottom; y += 30) {
        const auto& race = driver.log[i];
        c.Text(small, kRight + 16, y, "P" + std::to_string(race.position), race.position == 1 ? kGood : kText);
        c.Text(small, kRight + 70, y, fit(race.course, 330), kText);
        c.Text(small, kRight + 420, y, fit(carName(race.car), 310), kDim);
        c.Text(small, kRight + kRightW - 16, y, std::to_string(bspec::LevelAt(race.km)), kText, 2);
    }
    if (driver.log.empty()) c.Text(small, kRight + 16, y, "The next races will be listed here.", kDim);
    Footer(c, "{X}back");
    return std::move(c.px);
}
} // namespace gt2game
