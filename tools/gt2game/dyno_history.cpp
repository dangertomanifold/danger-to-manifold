#include "dyno_history.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "game/career/garage.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;
using career::history::Entry;
using career::history::kFirstRpm;
using career::history::kRpmStep;

namespace {
constexpr int kEcu = 6;
uint16_t RowOf(const CarConfig& c, int kind) {
    if (kind == 0) return c.activeStability;
    if (kind == 1) return c.brakes;
    if (kind == 2) return c.brakeController;
    if (kind <= 5) return c.clutch;
    if (kind == kEcu) return c.computer;
    if (kind <= 8) return c.displacement;
    if (kind == 9) return c.engineBalance;
    if (kind <= 12) return c.flywheel;
    if (kind <= 15) return c.gearbox;
    if (kind <= 0x11) return c.intercooler;
    if (kind <= 0x14) return c.lightweight;
    if (kind <= 0x19) return c.lsd;
    if (kind <= 0x1C) return c.muffler;
    if (kind <= 0x1F) return c.naTune;
    if (kind == 0x20) return c.portPolish;
    if (kind == 0x21) return c.propellerShaft;
    if (kind == 0x22) return c.racingModify;
    if (kind <= 0x25) return c.suspension;
    if (kind == 0x26) return c.tractionControl;
    if (kind <= 0x2D) return c.tyresFront;
    return c.turboKit;
}
double PowerAt(const Entry& e, size_t i) { return e.torque10[i] / 10.0 * (kFirstRpm + int(i) * kRpmStep) / 7023.5; }
double PeakTorque(const Entry& e) { return *std::max_element(e.torque10.begin(), e.torque10.end()) / 10.0; }
std::string Place(int n) {
    const int tens = n % 100;
    return std::to_string(n) + (tens / 10 == 1 ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th");
}
std::string Short(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && Canvas::Width(f, s + "...") > width) {
        while (s.size() > 1 && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();
        s.pop_back();
    }
    return s + "...";
}
} // namespace

std::vector<int> FittedParts(const CarParamTables& tables, uint32_t carId, const CarConfig& config) {
    std::vector<int> parts;
    const auto stock = CatalogueCarConfig(tables, carId);
    for (int kind = 0; kind <= 0x31; kind++) {
        const int row = career::PartRow(tables, kind, carId);
        if (row >= 0 && RowOf(config, kind) == uint16_t(row) && !(stock && RowOf(*stock, kind) == uint16_t(row))) parts.push_back(kind);
    }
    return parts;
}

Entry RunEntry(char kind, uint32_t day, const DynoRun& run, std::vector<int> parts, std::string text) {
    Entry e;
    e.kind = kind, e.day = day, e.parts = std::move(parts), e.text = std::move(text);
    const auto tenth = [](double v) { return std::round(v * 10) / 10; };
    e.power = tenth(run.peakPower), e.hotPower = tenth(run.hotPower), e.percent = tenth(run.percent);
    for (const auto& p : run.cold) e.torque10.push_back(int(std::lround(p.torqueNm * 10)));
    return e;
}

DynoHistory::DynoHistory(std::string carName, Entry factory, std::vector<Entry> entries, std::function<std::string(int)> partName)
    : name_(std::move(carName)), entries_(std::move(entries)), partName_(std::move(partName)) {
    entries_.insert(entries_.begin(), std::move(factory));
    selected_ = int(entries_.size()) - 1;
    Follow();
}

void DynoHistory::Follow() {
    after_ = selected_;
    while (after_ > 0 && !entries_[size_t(after_)].Measured()) after_--;
}

bool DynoHistory::Move(int by) {
    const int to = std::clamp(selected_ + by, 0, int(entries_.size()) - 1);
    if (to == selected_) return false;
    selected_ = to;
    Follow();
    return true;
}

bool DynoHistory::MoveBefore(int by) {
    for (int i = before_ + by; i >= 0 && i < int(entries_.size()); i += by)
        if (entries_[size_t(i)].Measured()) return before_ = i, true;
    return false;
}

std::vector<int> DynoHistory::NewParts() const {
    const auto &a = entries_[size_t(before_)].parts, &b = entries_[size_t(after_)].parts;
    std::vector<int> out;
    std::copy_if(b.begin(), b.end(), std::back_inserter(out), [&](int k) { return std::find(a.begin(), a.end(), k) == a.end(); });
    return out;
}
std::vector<int> DynoHistory::Removed() const {
    const auto &a = entries_[size_t(before_)].parts, &b = entries_[size_t(after_)].parts;
    std::vector<int> out;
    std::copy_if(a.begin(), a.end(), std::back_inserter(out), [&](int k) { return std::find(b.begin(), b.end(), k) == b.end(); });
    return out;
}

std::string DynoHistory::Title(size_t i) const {
    const Entry& e = entries_[i];
    if (i == 0) return "Factory";
    switch (e.kind) {
    case Entry::kArrived: return e.laps ? "Bought used, " + Thousands(e.laps * 100) + " km" : "New in the garage";
    case Entry::kRace: return (e.position ? Place(e.position) : std::string("Not finished")) + ", " + e.text;
    case Entry::kQuarter: return Format("1/4 mile, %.3f s", e.value / 1000.0) + (e.text.empty() ? "" : ", " + e.text);
    case Entry::kDrift: return "Drift, " + Thousands(e.value) + " points";
    case Entry::kTuner: return Format("Tuner, map at %.0f%%", e.percent);
    case Entry::kMap: return Format("Own map at %.0f%%", e.percent);
    default: break;
    }
    // What is new against the last run: engine parts first, the part's own name.
    size_t last = i - 1;
    while (last > 0 && !entries_[last].Measured()) last--;
    const auto& old = entries_[last].parts;
    std::vector<int> fresh;
    std::copy_if(e.parts.begin(), e.parts.end(), std::back_inserter(fresh), [&](int k) { return std::find(old.begin(), old.end(), k) == old.end(); });
    if (fresh.empty()) {
        const bool less = std::any_of(old.begin(), old.end(), [&](int k) { return std::find(e.parts.begin(), e.parts.end(), k) == e.parts.end(); });
        return less ? "Parts removed" : last == 0 && e.kind == Entry::kRun ? "First dyno run" : "Dyno run";
    }
    const auto weight = [](int k) { return k >= 0x2E ? 0 : k >= 0x1A && k <= 0x20 ? 1 : (k >= 6 && k <= 9) || k == 0x10 || k == 0x11 ? 2 : 3; };
    std::stable_sort(fresh.begin(), fresh.end(), [&](int a, int b) { return weight(a) < weight(b); });
    return partName_(fresh[0]) + (fresh.size() > 1 ? Format(" +%d", int(fresh.size()) - 1) : "");
}

std::vector<uint32_t> DynoHistory::Draw(int money) const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    Header(c, "Car History", name_, money);

    // The entries, oldest at the top.
    constexpr int kListX = 40, kTop = 69, kListW = 440, kRowH = 50, kRows = 11;
    const int count = int(entries_.size()), first = std::clamp(selected_ - kRows / 2, 0, std::max(0, count - kRows));
    Panel(c, kListX, kTop, kListW, kRows * kRowH + 8);
    double power = 0;
    for (int i = 0; i < count; i++) {
        const Entry& e = entries_[size_t(i)];
        const double change = e.Measured() && i ? e.power - power : 0;
        if (e.Measured()) power = e.power;
        if (i < first || i >= first + kRows) continue;
        const int y = kTop + 4 + (i - first) * kRowH;
        const bool chosen = i == selected_;
        c.Box(kListX + 4, y, kListW - 8, kRowH - 4, chosen ? kMain : kPanel);
        if (i == before_) c.Box(kListX + 4, y, 5, kRowH - 4, chosen ? kBack : kText); // the run compared with
        const uint32_t ink = chosen ? kBack : kText, dim = chosen ? Grey(50) : kDim;
        const bool won = e.kind == Entry::kRace && e.position == 1;
        c.Text(small, kListX + 18, y + 1, Short(small, Title(size_t(i)), e.Measured() ? 290 : 400), won && !chosen ? kWarn : ink);
        std::string second = i ? Format("Day %u", e.day) : "As it was sold";
        if (e.kind == Entry::kRace && e.laps) second += Format(", %d laps", e.laps);
        if (e.kind == Entry::kQuarter) second += Format(", %.0f km/h, %d %s", e.position / 10.0, gt2::FromHistoryPower(int(std::lround(e.power))), gt2::PowerWordUp());
        if (e.kind == Entry::kDrift) second += ", " + e.text;
        if (e.kind == Entry::kArrived && e.value > 0) second += ", $" + Thousands(e.value);
        c.Text(small, kListX + 18, y + 22, second, dim);
        if (!e.Measured()) continue;
        c.Text(small, kListX + kListW - 16, y + 1, Format("%.0f %s", gt2::PowerShown(e.power), gt2::PowerWordUp()), ink, 2);
        if (std::abs(change) >= .5) c.Text(small, kListX + kListW - 16, y + 22, Format("%+.0f", change), chosen ? kBack : change > 0 ? kGood : kBad, 2);
    }
    if (first > 0) c.Text(small, kListX + kListW / 2, kTop - 6, "...", kDim, 1);

    // Two runs in one graph.
    const Entry &before = entries_[size_t(before_)], &after = entries_[size_t(after_)];
    constexpr int kX = 495, kW = 745, kH = 330;
    Panel(c, kX, kTop, kW, kH);
    const int gx = kX + 54, gy = kTop + 38, gw = kW - 76, gh = kH - 68;
    double top = 100;
    size_t points = 0;
    for (const Entry* e : {&before, &after}) {
        top = std::max({top, gt2::PowerShown(e->power), gt2::TorqueShown(PeakTorque(*e))}), points = std::max(points, e->torque10.size());
        for (size_t i = 0; i < e->torque10.size(); i++) top = std::max(top, gt2::PowerShown(PowerAt(*e, i)));
    }
    top = std::ceil(top * 1.05 / 100) * 100;
    const double last = kFirstRpm + double(points) * kRpmStep;
    const auto X = [&](double rpm) { return gx + (rpm - kFirstRpm) / (last - kFirstRpm) * gw; };
    const auto Y = [&](double v) { return gy + gh - v / top * gh; };
    for (int v = 0; v <= int(top); v += top > 500 ? 200 : 100) c.Box(gx, int(Y(v)), gw, 1, kLine), c.Text(small, gx - 8, int(Y(v)) - small.height / 2, std::to_string(v), kDim, 2);
    for (int rpm = 2000, step = last > 9500 ? 2000 : 1000; rpm < last; rpm += step) c.Text(small, int(X(rpm)), gy + gh + 4, std::to_string(rpm), kDim, 1);
    const auto rpmOf = [](size_t i) { return kFirstRpm + int(i) * kRpmStep; };
    if (before_ != after_) // the gain between the two power curves
        for (size_t i = 0; i < std::min(before.torque10.size(), after.torque10.size()); i++) {
            const double a = Y(gt2::PowerShown(PowerAt(before, i))), b = Y(gt2::PowerShown(PowerAt(after, i)));
            const int x0 = int(X(rpmOf(i))), x1 = std::min(int(X(rpmOf(i + 1))), gx + gw);
            if (i + 1 >= std::min(before.torque10.size(), after.torque10.size())) break;
            const double a1 = Y(gt2::PowerShown(PowerAt(before, i + 1))), b1 = Y(gt2::PowerShown(PowerAt(after, i + 1)));
            for (int x = x0; x < x1; x++) {
                const double t = double(x - x0) / (x1 - x0), p = a + (a1 - a) * t, q = b + (b1 - b) * t;
                for (int y = int(std::min(p, q)); y < int(std::max(p, q)); y++) c.Blend(x, y, q < p ? kMain : kBad, .16);
            }
        }
    const auto plot = [&](const Entry& e, bool watts, uint32_t colour, double width) {
        const auto value = [&](size_t i) { return watts ? gt2::PowerShown(PowerAt(e, i)) : gt2::TorqueShown(e.torque10[i] / 10.0); };
        for (size_t i = 1; i < e.torque10.size(); i++) c.Line(X(rpmOf(i - 1)), Y(value(i - 1)), X(rpmOf(i)), Y(value(i)), colour, width);
    };
    if (before_ != after_) plot(before, false, Grey(96), 2), plot(before, true, Grey(190), 2.5);
    plot(after, false, kSteel, 3), plot(after, true, kMain, 3);
    c.Text(small, gx, kTop + 7, gt2::PowerWordUp(), kMain), c.Text(small, gx + 34, kTop + 7, gt2::TorqueWord(), kSteel);
    if (before_ != after_) c.Text(small, gx + gw, kTop + 7, Short(small, "Grey: " + Title(size_t(before_)), 420), kDim, 2);

    // The figures.
    constexpr int kY = kTop + kH + 12, kLowH = kRows * kRowH + 8 - kH - 12, kCol[] = {kX + 16, kX + 330, kX + 460, kX + 600};
    Panel(c, kX, kY, kW, kLowH);
    c.Text(small, kCol[1], kY + 6, "Power", kDim), c.Text(small, kCol[2], kY + 6, "Torque", kDim), c.Text(small, kCol[3], kY + 6, "Map", kDim);
    const auto row = [&](int y, const std::string& label, const Entry& e, uint32_t ink) {
        c.Text(small, kCol[0], y + 5, Short(small, label, 300), ink);
        c.Text(medium, kCol[1], y, Format("%.0f %s", gt2::PowerShown(e.power), gt2::PowerWordUp()), ink), c.Text(medium, kCol[2], y, Format("%.0f %s", gt2::TorqueShown(PeakTorque(e)), gt2::TorqueWord()), ink);
        if (&e != &entries_[0]) c.Text(medium, kCol[3], y, Format("%.0f%%", e.percent), ink);
    };
    if (before_ != after_) row(kY + 28, "Before: " + Title(size_t(before_)), before, Grey(190));
    row(kY + 58, "After: " + Title(size_t(after_)), after, kText);
    if (before_ != after_) {
        const double gain = after.power - before.power, torque = PeakTorque(after) - PeakTorque(before);
        c.Text(small, kCol[0], kY + 93, "Difference", kDim);
        c.Text(medium, kCol[1], kY + 88, Format("%+.0f %s", gt2::PowerShown(gain), gt2::PowerWordUp()), gain > .5 ? kGood : gain < -.5 ? kBad : kDim);
        c.Text(medium, kCol[2], kY + 88, Format("%+.0f %s", gt2::TorqueShown(torque), gt2::TorqueWord()), torque > .5 ? kGood : torque < -.5 ? kBad : kDim);
        if (before.power > 0) c.Text(medium, kCol[3], kY + 88, Format("%+.0f%%", gain / before.power * 100), kDim);
    }
    std::string parts;
    const auto list = [&](const std::vector<int>& kinds, const char* sign) { for (int k : kinds) parts += (parts.empty() ? "" : ",  ") + std::string(sign) + std::string(gt2::lang::Tr(partName_(k))); };
    list(NewParts(), "+ "), list(Removed(), "- ");
    if (parts.empty()) parts = before_ == after_ ? "" : "Same parts, only the map is different.";
    int y = kY + 126;
    for (std::string_view s = gt2::lang::Tr(parts); !s.empty() && y < kY + kLowH - small.height;) {
        size_t end = s.size();
        while (end != std::string_view::npos && end > 0 && Canvas::Width(small, s.substr(0, end)) > kW - 32) end = s.rfind(' ', end - 1);
        if (end == std::string_view::npos || end == 0) end = s.size();
        const bool cut = end < s.size() && y + 2 * (small.height + 2) > kY + kLowH;
        c.Text(small, kX + 16, y, cut ? std::string(s.substr(0, std::min(end, s.size()))) + " ..." : std::string(s.substr(0, end)), kText);
        s.remove_prefix(std::min(s.size(), end + 1)), y += small.height + 2;
    }

    int races = 0, wins = 0, runs = 0, quarter = 0;
    double km = 0;
    for (const auto& e : entries_) km += e.kind == Entry::kRace ? e.value / 10.0 : e.kind == Entry::kArrived ? e.laps * 100.0 : 0;
    for (const auto& e : entries_) races += e.kind == Entry::kRace, wins += e.kind == Entry::kRace && e.position == 1, runs += e.Measured();
    for (const auto& e : entries_) if (e.kind == Entry::kQuarter && (!quarter || e.value < quarter)) quarter = e.value;
    c.Text(small, 40, 634, Format("%d dyno run%s, %d race%s, %d win%s", runs - 1, runs == 2 ? "" : "s", races, races == 1 ? "" : "s", wins, wins == 1 ? "" : "s") + ", " + Thousands(int(std::lround(km))) + " km" + (quarter ? Format(", best 1/4 mile %.3f s", quarter / 1000.0) : ""), kText);
    Footer(c, "{U}choose     {LB}{RB} compare with     {X}back");
    return std::move(c.px);
}

} // namespace gt2game
