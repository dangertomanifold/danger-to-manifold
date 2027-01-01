// The dyno's Advanced pages: the ECU's maps from a list, each opened in a window of its own, and the engine held on the rollers at any cell.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "dyno_page.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;
namespace {
const auto &kS = font::kSmall, &kM = font::kMedium;
constexpr int kX = 40, kY = 69, kListW = 268, kH = 559, kWinX = 320, kWinW = 920, kPitch = 27;
constexpr int kColumns = dyno::kColumns;
std::string CellValue(dyno::Table t, int v) {
    if (t == dyno::kSparkTable) return std::to_string(v);
    if (t == dyno::kBoostTable) return Format(gt2::psi ? "%.1f" : "%.2f", gt2::BoostShown(v / 100.0));
    return Format("%.1f", v / 10.0);
}
int StepOf(dyno::Table t, bool diesel) { return t == dyno::kSparkTable || (t == dyno::kMixtureTable && !diesel) ? 1 : 5; }
bool ByPedal(dyno::Table t) { return t == dyno::kBoostTable || t == dyno::kFuelTable; }
const char* Unit(dyno::Table t, bool diesel) {
    switch (t) {
    case dyno::kSparkTable: return "° before TDC";
    case dyno::kMixtureTable: return diesel ? "most fuel, mg per stroke" : "air to fuel";
    case dyno::kBoostTable: return gt2::BoostWord();
    default: return "mg per stroke";
    }
}
std::array<const char*, 2> About(dyno::Table t, bool diesel) {
    switch (t) {
    case dyno::kSparkTable: return diesel ? std::array{"When the fuel goes in, in degrees before top dead centre.", "Late is hot, too early costs torque."}
                                          : std::array{"When the spark comes, in degrees before top dead centre.", "More is more power, until it knocks."};
    case dyno::kMixtureTable: return diesel ? std::array{"The most fuel the ECU gives for the air in the manifold.", "Torque grows with it down to AFR 17.6, then it is only smoke."}
                                            : std::array{"The mixture the ECU aims for. 12.6 is about best power.", "Lower is richer: cooler, and further from knock."};
    case dyno::kBoostTable: return {"The boost the ECU asks for at each pedal position.", "The turbo decides how much of it arrives, and when."};
    case dyno::kFuelTable: return {"What the driver asks for with the pedal.", "The smoke limiter and the torque limiter can hold it back."};
    default: return {"The most fuel at each speed, to protect the engine and the clutch.", "Raise it once the smoke limiter is no longer in the way."};
    }
}
void Triangle(Canvas& c, const std::array<std::array<double, 2>, 3>& p, uint32_t colour) {
    const double area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]);
    if (std::abs(area) < 1e-9) return;
    const auto [x0, x1] = std::minmax({p[0][0], p[1][0], p[2][0]});
    const auto [y0, y1] = std::minmax({p[0][1], p[1][1], p[2][1]});
    for (int y = int(y0); y <= int(y1) + 1; y++)
        for (int x = int(x0); x <= int(x1) + 1; x++) {
            bool in = true;
            for (size_t k = 0; k < 3 && in; k++) {
                const auto &a = p[(k + 1) % 3], &b = p[(k + 2) % 3];
                in = ((a[0] - x) * (b[1] - y) - (a[1] - y) * (b[0] - x)) / area >= -1e-3;
            }
            if (in) c.Blend(x, y, colour, 1);
        }
}
uint32_t Height(double t) { return t < .5 ? Mix(Rgb(40, 84, 150), Rgb(60, 150, 100), t * 2) : Mix(Rgb(60, 150, 100), kMain, t * 2 - 1); }
void Surface(Canvas& c, const std::vector<int>& cells, int x, int y, int w, int h) { // the lowest row is the far edge
    const int rows = int(cells.size()) / kColumns;
    const auto [low, high] = std::minmax_element(cells.begin(), cells.end());
    const double lo = *low, span = std::max(1, *high - *low);
    const auto value = [&](int r, int k) { return cells[size_t((rows - 1 - r) * kColumns + k)]; };
    const auto at = [&](int r, int k) {
        const double u = double(k) / (kColumns - 1), d = rows > 1 ? double(r) / (rows - 1) : 0;
        return std::array<double, 2>{x + w * (.24 * (1 - d) + .76 * u), y + h * (.42 + .50 * d + .08 * u) - (value(r, k) - lo) / span * h * .42};
    };
    if (rows == 1) {
        for (int k = 0; k + 1 < kColumns; k++) c.Line(at(0, k)[0] - w * .12, at(0, k)[1] + h * .4, at(0, k + 1)[0] - w * .12, at(0, k + 1)[1] + h * .4, kMain, 4);
        return;
    }
    for (int r = 0; r + 1 < rows; r++)
        for (int k = 0; k + 1 < kColumns; k++) {
            const std::array q{at(r, k), at(r, k + 1), at(r + 1, k + 1), at(r + 1, k)};
            const double mean = (value(r, k) + value(r, k + 1) + value(r + 1, k) + value(r + 1, k + 1)) / 4.0;
            const uint32_t colour = Mix(kBack, Height((mean - lo) / span), .85);
            Triangle(c, {q[0], q[1], q[2]}, colour), Triangle(c, {q[0], q[2], q[3]}, colour);
            for (size_t e = 0; e < 4; e++) c.Line(q[e][0], q[e][1], q[(e + 1) % 4][0], q[(e + 1) % 4][1], Grey(20), 1);
        }
}
} // namespace

// ---------------------------------------------------------------- the pages' state

void DynoVisit::AskMode() {
    if (!dyno::TablesFit(parts_) && !parts_.Mechanical()) return; // the page is the simple one, as it has always been
    screen_ = kChooser, advancedChosen_ = Advanced();
    MeasureMaps();
}

void DynoVisit::ChooseMode(int dx) { if (dx && !parts_.Mechanical()) advancedChosen_ = dx > 0; }

void DynoVisit::EnterMode() {
    live_ = false;
    if (map_.sets && advancedChosen_ != Advanced()) {
        Stow();
        const bool first = advancedChosen_ && !map_.sets->at[dyno::kAdvanced].tables;
        if (first) TablesFromSimple();
        else map_ = dyno::SetMode(map_, advancedChosen_ ? int(dyno::kAdvanced) : int(dyno::kNormal));
        if (!advancedChosen_ && untouched_ && map_.sets->at[dyno::kAdvanced].tables && map_.sets->at[dyno::kAdvanced].tables->SameCells(*untouched_)
            && !(stored_.sets && stored_.sets->at[dyno::kAdvanced].tables)) { // only looked at: there is no Advanced map yet
            auto sets = std::make_shared<dyno::ModeSets>(*map_.sets);
            sets->at[dyno::kAdvanced] = stored_.sets ? stored_.sets->at[dyno::kAdvanced] : sets->at[dyno::kNormal];
            map_.sets = std::move(sets), untouched_ = nullptr;
        }
        Pull();
        hasPrevious_ = false;
        message_ = !advancedChosen_ ? "Your Normal map. Flash the ECU to start on it." : first ? "Your Simple map as full tables. Pick one and open it. From here it is yours, up to 100%." : "Your Advanced map. Pick a table and open it. Flash the ECU to start on it.";
    }
    screen_ = advancedChosen_ ? kList : kClassic;
    row_ = kButtons, column_ = kPull, listButtons_ = false;
    if (advancedChosen_) MakeList();
}

void DynoVisit::MakeList() {
    entries_.clear();
    const auto group = [&](const char* name) { entries_.push_back({name, "", -2}); };
    const auto table = [&](const char* name, dyno::Table t) { entries_.push_back({name, "", int(t)}); };
    const auto cells = [&](const char* name, const char* about, int row, int first, int count) { entries_.push_back({name, about, -1, row, first, count}); };
    const bool overrun = !parts_.pump, antilag = !parts_.diesel && dyno::AntilagFits(parts_);
    if (parts_.diesel) {
        group("Injection"), table("Fuel quantity", dyno::kFuelTable), table("Injection timing", dyno::kSparkTable);
        if (overrun) cells("Post-injection", "Late fuel when you lift: thumps, soot and a hotter exhaust.", kRevLimit, 2, 1);
    } else {
        group("Ignition"), table("Ignition timing", dyno::kSparkTable), cells("Overrun", "How late the spark comes when you lift. More is louder and hotter.", kRevLimit, 2, 1);
        group("Fuel"), table("Target AFR", dyno::kMixtureTable);
    }
    if (parts_.Turbo() && !parts_.springOnly) {
        group("Boost"), table("Requested boost", dyno::kBoostTable);
        if (!parts_.pump) cells("Boost by gear", "The share of the requested boost each gear gets. Less in the low gears saves the tyres.", kGears, 0, GearCells());
        if (antilag) cells("Antilag", "Keeps the turbo awake off the throttle, at the price of heat.", kRevLimit, 3, 1);
    }
    if (parts_.camMode) {
        group("Cams"), cells(parts_.camName, parts_.camMode == dyno::kCamAngle ? "Degrees of advance in five rpm zones." : "The speeds the cams change over at.", kCams, 0, CamCells());
        cells("Cams on / off", "Off holds the cams still.", kRevLimit, 4, 1);
    }
    group("Limiters");
    if (parts_.diesel) table("Smoke limiter", dyno::kMixtureTable), table("Torque limiter", dyno::kTorqueTable);
    cells("Rev limiter", "Where the engine is cut, and how.", kRevLimit, 0, 2);
    cells("Launch control", "Hold full throttle on the grid: the engine waits at these revs and builds boost.", kLaunch, 0, 2);
    cells("Flat shift", "Shifts with the throttle open: the ECU cuts the spark instead.", kLaunch, 2, 1);
    entry_ = 1;
    dyno::Map base = dyno::BaseMap(parts_, map_.seed);
    dyno::TakeOutKnock(base, parts_, true);
    base_ = dyno::TablesOf(parts_, base);
}

const DynoVisit::Entry* DynoVisit::Opened() const { return entry_ >= 0 && entry_ < int(entries_.size()) ? &entries_[size_t(entry_)] : nullptr; }
int DynoVisit::OpenTable() const { const auto* e = Opened(); return e ? e->table : -1; }

void DynoVisit::MoveList(int dx, int dy) {
    if (listButtons_) {
        if (dy < 0) listButtons_ = false;
        column_ = std::clamp(column_ + dx, 0, int(kButtonCount) - 1);
        return;
    }
    if (dx > 0 && !dy) { listButtons_ = true, column_ = kPull; return; }
    for (int to = entry_ + dy; dy; to += dy) {
        if (to < 0) return;
        if (to >= int(entries_.size())) { listButtons_ = true, column_ = kPull; return; }
        if (entries_[size_t(to)].table != -2) { entry_ = to; return; }
    }
}

void DynoVisit::OpenMap() {
    const auto* e = Opened();
    if (!e) return;
    screen_ = kTable, surface_ = false, live_ = false;
    if (e->table < 0) { row_ = e->row, column_ = e->first; return; }
    const int rows = int(map_.tables->cells[size_t(e->table)].size()) / kColumns;
    markRow_ = std::clamp(markRow_, 0, rows - 1), cellRow_ = std::clamp(cellRow_, 0, rows - 1);
    if (!placed_) { // on the path of the engine, in the middle of the revs
        placed_ = true, cellColumn_ = 7;
        double best = 1e9;
        const auto list = dyno::TableRows(parts_, dyno::Table(e->table));
        for (int r = 0; r < rows && !ByPedal(dyno::Table(e->table)); r++)
            if (const double off = std::abs(list[size_t(r)] - dyno::FullLoad(parts_, pulled_, dyno::ColumnZone(7))); off < best) best = off, cellRow_ = r;
    }
    markRow_ = cellRow_, markColumn_ = cellColumn_;
}

bool DynoVisit::OpenCells(int row, int first) {
    for (size_t i = 0; i < entries_.size(); i++) if (const auto& e = entries_[i]; e.table == -1 && e.row == row && e.first == first) return entry_ = int(i), listButtons_ = false, OpenMap(), true;
    return false;
}

void DynoVisit::CloseMap() {
    if (screen_ == kTable) screen_ = kList, row_ = kButtons, column_ = kPull, listButtons_ = false, live_ = false;
}

void DynoVisit::MoveCell(int dx, int dy, bool mark) {
    const auto* e = Opened();
    if (!e) return;
    if (e->table < 0) { column_ = std::clamp(column_ + dx, e->first, e->first + e->count - 1); return; }
    const int rows = int(map_.tables->cells[size_t(e->table)].size()) / kColumns;
    cellRow_ = std::clamp(cellRow_ + dy, 0, rows - 1), cellColumn_ = std::clamp(cellColumn_ + dx, 0, kColumns - 1);
    if (!mark) markRow_ = cellRow_, markColumn_ = cellColumn_;
}

template <class F> void DynoVisit::EditCells(F&& value) {
    const int table = OpenTable();
    if (table < 0 || !map_.tables) return;
    const Tuning tuning(*this);
    dyno::Tables next = *map_.tables;
    auto& cells = next.cells[size_t(table)];
    const auto was = cells;
    const int low = dyno::TableLimit(parts_, dyno::Table(table), false), high = dyno::TableLimit(parts_, dyno::Table(table), true);
    for (int r = std::min(cellRow_, markRow_); r <= std::max(cellRow_, markRow_); r++)
        for (int k = std::min(cellColumn_, markColumn_); k <= std::max(cellColumn_, markColumn_); k++)
            cells[size_t(r * kColumns + k)] = std::clamp(value(was, r, k), low, high);
    if (cells == was) return;
    if (stored_.tables && next.SameCells(*stored_.tables)) map_.tables = stored_.tables, dyno::SetTables(map_, parts_, *stored_.tables);
    else dyno::SetTables(map_, parts_, std::move(next));
}

void DynoVisit::ChangeCells(int by) {
    const int table = OpenTable();
    if (table < 0) return;
    const int step = StepOf(dyno::Table(table), parts_.diesel) * by;
    EditCells([&](const std::vector<int>& was, int r, int k) { return was[size_t(r * kColumns + k)] + step; });
    TellCells();
}

void DynoVisit::SmoothCells() {
    const int table = OpenTable();
    if (table < 0) return;
    const int step = StepOf(dyno::Table(table), parts_.diesel);
    EditCells([&](const std::vector<int>& was, int r, int k) { // half way to the mean of the neighbours
        const int rows = int(was.size()) / kColumns;
        double sum = 0;
        int n = 0;
        for (int j = std::max(0, r - 1); j <= std::min(rows - 1, r + 1); j++)
            for (int i = std::max(0, k - 1); i <= std::min(kColumns - 1, k + 1); i++) if (i != k || j != r) sum += was[size_t(j * kColumns + i)], n++;
        const int own = was[size_t(r * kColumns + k)];
        return own + int(std::lround((sum / n - own) / 2 / step)) * step;
    });
    message_ = "Smoothed towards the cells around.";
}

void DynoVisit::CellsToBase() {
    const int table = OpenTable();
    if (table < 0) return;
    EditCells([&](const std::vector<int>&, int r, int k) { return base_.cells[size_t(table)][size_t(r * kColumns + k)]; });
    message_ = "Back to the base map.";
}

void DynoVisit::AutoAfr() { // every cell to the mixture that pulls best there without knock, smoke or a glowing manifold
    if (!map_.tables) return;
    const Tuning tuning(*this);
    const double before = run_.peakPower;
    dyno::Map m = map_;
    const auto t = std::make_shared<dyno::Tables>(*map_.tables);
    m.tables = t;
    auto& cells = t->cells[dyno::kMixtureTable];
    const auto rows = dyno::TableRows(parts_, dyno::kMixtureTable);
    const double heat = dyno::RaceHeat(map_);
    const int step = StepOf(dyno::kMixtureTable, parts_.diesel);
    if (parts_.diesel) std::fill(t->cells[dyno::kTorqueTable].begin(), t->cells[dyno::kTorqueTable].end(), dyno::TableLimit(parts_, dyno::kTorqueTable, true)); // only while it looks
    for (size_t r = 0; r < rows.size(); r++)
        for (int k = 0; k < kColumns; k++) {
            int& cell = cells[r * size_t(kColumns) + size_t(k)];
            if (!parts_.diesel && rows[r] < 100) { cell = rows[r] <= 60 ? 147 : 138; continue; } // cruising
            const double zone = dyno::ColumnZone(k);
            int best = cell;
            double most = -1e9;
            const int low = parts_.diesel ? 20 : 114, high = parts_.diesel ? 1500 : 133;
            for (int v = low; v <= high; v += step) {
                cell = v;
                const auto z = dyno::ReadHeld(parts_, m, zone, rows[r], heat);
                if (parts_.diesel && z.afr < 16.8) break; // richer from here on
                const double value = MixtureValue(z);
                if (value > most) most = value, best = v;
            }
            cell = best;
        }
    dyno::Tables next = *map_.tables;
    next.cells[dyno::kMixtureTable] = cells;
    dyno::SetTables(map_, parts_, std::move(next));
    Pull();
    message_ = Format("Auto AFR: %.0f %s > %.0f %s. %s", gt2::PowerShown(before), gt2::PowerWordUp(), gt2::PowerShown(run_.peakPower), gt2::PowerWordUp(), parts_.diesel ? "Now see if the torque limiter is in the way." : "Boost and ignition are yours.");
}

void DynoVisit::TellCells() { // which limit is in the way, and whether the engine comes here at all
    const int table = OpenTable();
    message_.clear();
    if (table < 0) return;
    if (showDrive_ && !live_) {
        if (!logged_[size_t(table)][size_t(cellRow_ * kColumns + cellColumn_)].frames) message_ = "You did not drive through this cell.";
        return;
    }
    const double zone = dyno::ColumnZone(cellColumn_), full = dyno::FullLoad(parts_, map_, zone);
    const auto& t = *map_.tables;
    if (parts_.diesel && !live_ && table != dyno::kSparkTable && table != dyno::kBoostTable) {
        const double smoke = dyno::TableAt(parts_, t, dyno::kMixtureTable, zone, full), pedal = dyno::TableAt(parts_, t, dyno::kFuelTable, zone, 100), torque = dyno::TableAt(parts_, t, dyno::kTorqueTable, zone, 0);
        const char* who = smoke <= pedal && smoke <= torque ? "smoke limiter" : torque <= pedal ? "torque limiter" : "fuel quantity";
        message_ = Format("Flat out at %d rpm the %s decides: %.1f mg.", dyno::ZoneSpeed(parts_, zone), who, std::min({smoke, pedal, torque}) / 10);
    } else if (!live_ && table != dyno::kTorqueTable) {
        const auto rows = dyno::TableRows(parts_, dyno::Table(table));
        const int at = rows[size_t(cellRow_)];
        const int gap = rows.size() > 1 ? std::abs(rows[size_t(std::max(1, cellRow_)) - 1] - rows[size_t(std::max(1, cellRow_))]) : 0;
        const bool there = ByPedal(dyno::Table(table)) ? cellRow_ == 0 : std::abs(at - full) < gap;
        if (!there) message_ = "Flat out the engine does not run here. {Y} holds it at this cell.";
    }
}

// ---------------------------------------------------------------- held on the rollers

void DynoVisit::ToggleLive() {
    if (OpenTable() < 0) return;
    live_ = !live_;
    message_ = live_ ? "Live: the dyno brake holds the revs here. Change the cell and watch." : "";
    if (!live_) return;
    liveMap_ = map_;
    if (liveMap_.tables && !liveMap_.tables->ready) live_ = false;
    liveCurve_ = Curve(config_, &liveMap_, 0);
}

double DynoVisit::HeldZone() const { return std::min(dyno::ColumnZone(cellColumn_), (RevLimit() * 100.0 / parts_.revScale100 - 2500) / 1000 - .02); }

double DynoVisit::HeldLoad(bool* reached) const {
    const int table = OpenTable();
    const double zone = HeldZone(), most = dyno::MostLoad(parts_, zone);
    double load = 100;
    if (table == dyno::kSparkTable || table == dyno::kMixtureTable) load = dyno::TableRows(parts_, dyno::Table(table))[size_t(cellRow_)];
    else if (table == dyno::kTorqueTable) load = dyno::FullLoad(parts_, map_, zone);
    else {
        const double pedal = dyno::TableRows(parts_, dyno::Table(table))[size_t(cellRow_)];
        const double boost = parts_.Turbo() ? dyno::TableAt(parts_, *map_.tables, dyno::kBoostTable, zone, pedal) : 0;
        load = std::min(100.0 + boost, most) - (100 - pedal) * .5;
    }
    if (reached) *reached = load <= most + .5;
    return std::min(load, most);
}

DynoVisit::Held DynoVisit::Holding() const {
    Held h;
    if (!live_ || !map_.tables || OpenTable() < 0) return h;
    h.on = true, h.load = HeldLoad(&h.reached);
    const double zone = HeldZone(), heat = dyno::RaceHeat(map_), full = dyno::FullLoad(parts_, liveMap_, zone);
    h.rpm = (2500 + 1000 * zone) * parts_.revScale100 / 100, h.throttle = std::clamp(h.load / std::max(100.0, full), .1, 1.0);
    const dyno::Map running = dyno::Raced(map_, parts_), first = dyno::Raced(liveMap_, parts_);
    h.now = dyno::ReadHeld(parts_, map_, zone, h.load, heat, &running);
    if (OpenTable() == dyno::kFuelTable) { // the pedal's own fuel, where neither limiter is below it
        const double pedal = dyno::TableRows(parts_, dyno::kFuelTable)[size_t(cellRow_)], asked = dyno::TableAt(parts_, *map_.tables, dyno::kFuelTable, zone, pedal);
        dyno::Map one = map_;
        auto t = std::make_shared<dyno::Tables>(*map_.tables);
        for (int& v : t->cells[dyno::kTorqueTable]) v = std::min(v, int(asked));
        one.tables = t, h.now = dyno::ReadHeld(parts_, one, zone, h.load, heat, &running);
    }
    const double reference = std::max(1e-3, dyno::ReadHeld(parts_, liveMap_, zone, full, 0, &first).multiplier);
    double nm = 0;
    for (size_t i = 0; i < liveCurve_.size(); i++) if (liveCurve_[i].rpm <= h.rpm + 50 || !i) nm = liveCurve_[i].torqueNm;
    h.torqueNm = nm * h.now.multiplier / reference, h.power = h.torqueNm * h.rpm / 7023.5;
    return h;
}

void DynoVisit::ToggleDrive() {
    if (!drivenLog_) { message_ = "No drive on record yet. Flash the ECU, race the car and come back."; return; }
    showDrive_ = !showDrive_;
    FindTrouble();
    const auto knocks = trouble_[dyno::kSparkTable].size();
    if (!showDrive_) message_ = "The maps show the last pull.";
    else message_ = Format("Last drive, %d:%02d on the throttle. ", int(drivenLog_->Seconds()) / 60, int(drivenLog_->Seconds()) % 60) + (parts_.diesel ? trouble_[dyno::kMixtureTable].empty() ? "No smoke." : "Red cells smoked." : knocks ? "Red cells knocked." : "No knock.");
}

int DynoVisit::CellNear(dyno::Table t, double zone, double load) const {
    const auto rows = dyno::TableRows(parts_, t);
    size_t r = 0;
    for (size_t i = 0; i < rows.size(); i++) if (std::abs(rows[i] - load) < std::abs(rows[r] - load)) r = i;
    return int(r) * kColumns + std::clamp(int(std::lround((zone + 1.5) * 2)), 0, kColumns - 1);
}

void DynoVisit::FindTrouble() { // the cells the last pull went through, and what went wrong in them
    trace_.clear();
    for (auto& t : trouble_) t.clear();
    for (auto& p : plan_) p.clear(); // the arrows are for this path
    if (!pulled_.tables) return;
    if (showDrive_ && drivenLog_) {
        for (int k = 0; k < dyno::kTables; k++) {
            logged_[size_t(k)] = drivenLog_->Cells(parts_, dyno::Table(k));
            for (size_t i = 0; i < logged_[size_t(k)].size(); i++) {
                const auto& cell = logged_[size_t(k)][i];
                const bool bad = k == dyno::kSparkTable ? cell.knock > dyno::kKnockShown : k == dyno::kBoostTable ? cell.starved && !parts_.diesel : k == dyno::kMixtureTable && cell.frames >= 3 && (parts_.diesel ? cell.Afr() < dyno::kRichDiesel - .1 : cell.starved || cell.Afr() > 15.4 || cell.Afr() < dyno::kRichAfr - .3);
                if (bad) trouble_[size_t(k)].push_back(int(i));
            }
        }
        return;
    }
    const auto mark = [&](dyno::Table t, double zone, double load) {
        if (dyno::TableRows(parts_, t).empty()) return;
        const int cell = CellNear(t, zone, load);
        auto& list = trouble_[size_t(t)];
        if (std::find(list.begin(), list.end(), cell) == list.end()) list.push_back(cell);
    };
    for (int i = 5; i < dyno::kFinePoints; i++) {
        const double zone = -1.5 + i / 10.0, rpm = (2500 + 1000 * zone) * parts_.revScale100 / 100, load = dyno::FullLoad(parts_, pulled_, zone);
        if (rpm > RevLimit()) break;
        trace_.push_back({zone, load});
        const auto z = dyno::Read(parts_, pulled_, rpm, dyno::RaceHeat(pulled_));
        if (z.knock > dyno::kKnockShown) mark(dyno::kSparkTable, zone, load);
        if (parts_.diesel ? z.afr < dyno::kRichDiesel - .1 : z.afr > dyno::kLeanAfr + .05 || z.afr < dyno::kRichAfr - .3 || z.injectorDuty > 1) mark(dyno::kMixtureTable, zone, load);
        if (z.misfire > 1e-6) mark(dyno::kBoostTable, zone, 100);
    }
}

// ---------------------------------------------------------------- the pictures

// The question at the door: what each mode does, and under it the maps it answers for, with their state, in the colours they have over the gauges, darker for the light page (race_gauges.cpp).
void DynoVisit::DrawChooser(Canvas& c, int money) const {
    static constexpr uint32_t kColours[dyno::kModes] = {page::Rgb(132, 62, 214), page::Rgb(20, 104, 224), page::Rgb(10, 138, 62), page::Rgb(222, 40, 36)};
    for (auto& p : c.px) p = kBack;
    DynoHeader(c, name_, money);
    c.Text(kM, 640, 70, "How do you want to tune?", kText, 1);
    const bool boost = parts_.Turbo();
    if (parts_.Mechanical()) { // no Advanced: in its place, what this old technology is and why less comes out of it
        const bool stock = dyno::StockFuelling(parts_), screw = boost && !parts_.springOnly;
        const std::vector<std::string> left = {
            parts_.pump ? "A mechanical injection pump. No ECU, no maps." : stock ? "Mechanical fuelling. No ECU, no maps." : "Carburettors and a distributor. No ECU, no maps.",
            parts_.pump ? "Fuel screw: more or less fuel at every rpm." : stock ? "Mixture screw: richer or leaner at every rpm." : "Main jet: the whole range. Air jet: the top end.",
            parts_.pump ? "Pump timing: turn the pump, all of it moves." : "Distributor: turn it, the whole curve moves.",
            !boost ? "No turbo, so no boost to set." : screw ? "Boost screw (MBC): one pressure for every rpm." : "Boost: held by a spring. An MBC lets you set it.",
            "", "Safe setup first, then the tuner: $" + Thousands(TunerPrice()) + ", up to 80%.", "By hand you can go further.", "", "One setup, always on. Save it and drive."};
        std::vector<std::string> right = {"An ECU has a cell for every rpm and load. Here one", "screw moves everything. Set it right for the top, and", "the bottom is wrong. Set it for the bottom, and the", "top is wrong. You always look for the middle.", ""};
        for (const char* line : parts_.pump ? std::array<const char*, 4>{"The pump can't see hot air or a hot exhaust. Too much", "fuel is black smoke and heat, and nothing takes it out", "for you. So you leave a margin.", ""}
                                            : std::array<const char*, 4>{"There is no knock sensor and no correction for a hot", "engine or hot air. Nothing saves the engine for you,", "so you leave a margin on fuel and timing.", ""}) right.push_back(line);
        if (boost) for (const char* line : {"An MBC is a valve in a hose. It holds one pressure and", "can't take boost out when the engine gets hot.", ""}) right.push_back(line);
        right.push_back("That margin is power you don't get. That is why the"), right.push_back("same engine makes more with an ECU.");
        for (int i = 0; i < 2; i++) {
            const int x = 40 + i * 610;
            Panel(c, x, 114, 590, 506, !i);
            if (!i) c.Round(x + 3, 117, 584, 46, 11, kMain);
            c.Text(kM, x + 295, 120, i ? "Old school tuning" : "Screws", i ? kText : kBack, 1);
            int y = 180;
            for (const auto& line : i ? right : left) c.Text(kS, x + 24, y, line, kText), y += 30;
        }
        c.Text(kS, 1240, 686, "{A}confirm   {X}exit", kDim, 2);
        return;
    }
    const std::string lines[2][5] = {
        {"For a good, safe map without much work.", boost ? "One page: boost, fuel and ignition in five rpm zones." : "One page: fuel and ignition in five rpm zones.",
         "Base map first, then the tuner: $" + Thousands(TunerPrice()) + ", up to 80%.", "By hand you can take it further, up to 90%.", "You tune only Normal. The other two follow it."},
        {"For all of the power, and to learn real tuning.", "Every map is a full table: rpm across, load down.", "No tuner. You set the cells, the tutorial shows which.",
         "No limit: 100%, and safe if you tune it well.", "You tune only Advanced. The Simple maps stay as they are."}};
    const auto cards = MapCards();
    for (int i = 0; i < 2; i++) {
        const bool on = advancedChosen_ == (i == 1);
        const int x = 40 + i * 610;
        Panel(c, x, 114, 590, 506, on);
        if (on) c.Round(x + 3, 117, 584, 46, 11, kMain);
        c.Text(kM, x + 295, 120, i ? "Advanced" : "Simple", on ? kBack : kText, 1);
        for (int k = 0; k < 5; k++) c.Text(kS, x + 24, 174 + k * 29, lines[i][k], kText);
        c.Box(x + 22, 328, 546, 1, kLine);
        c.Text(kS, x + 24, 338, i ? "Makes one map" : "Makes three maps", kMain);
        int y = 372;
        for (const int mode : i ? std::vector<int>{dyno::kAdvanced} : std::vector<int>{dyno::kNormal, dyno::kEco, dyno::kAggressive}) {
            const auto card = std::find_if(cards.begin(), cards.end(), [&](const auto& m) { return int(m.mode) == mode; });
            const uint32_t colour = kColours[size_t(mode)]; // lit when it is in the ECU, only an outline when it is not
            if (card->on) c.Round(x + 14, y - 6, 562, 62, 11, kMain), c.Round(x + 16, y - 4, 558, 58, 9, kBack);
            c.Round(x + 24, y + 4, 142, 40, 11, colour);
            if (!card->ready) c.Round(x + 26, y + 6, 138, 36, 9, kBack);
            c.Text(kM, x + 95, y + 5, card->name, card->ready ? kBack : colour, 1);
            c.Text(kS, x + 182, y - 2, card->use, kText);
            c.Text(kS, x + 182, y + 26, card->state + (card->ready && card->power > 0 ? Format(", %.0f %s", gt2::PowerShown(card->power), gt2::PowerWordUp()) : std::string()), card->ready ? colour : kDim);
            y += 80;
        }
        if (!i) continue;
        c.Text(kS, x + 24, y, "Only here", kMain);
        c.Text(kS, x + 24, y + 32, boost ? "Launch control, flat shift and boost by gear" : "Launch control and flat shift", kText);
        c.Text(kS, x + 24, y + 61, "Live: hold the car at any rpm and load, and watch it", kText);
        c.Text(kS, x + 24, y + 90, "The log of your last drive, on the tables", kText);
    }
    c.Text(kS, 640, 634, Flashed() ? "In a race: D-pad left or right to MAP, up or down changes it. The lamp over the gauges shows which one is on." : "Tune, then press Flash ECU. In a race the D-pad changes the maps.", kText, 1);
    c.Box(40, 670, 340, 38, tutorial_ ? kMain : kPanel), c.Text(kS, 210, 676, tutorial_ ? "{R3} Tutorial in Advanced: on" : "{R3} Tutorial in Advanced: off", tutorial_ ? kBack : kText, 1);
    c.Text(kS, 1240, 686, "{S} choose   {A}confirm   {X}exit", kDim, 2);
}

std::string DynoVisit::CellText(int row, int column) const {
    if (row == kCams) {
        const auto span = dyno::CamSpanOf(parts_, map_);
        if (map_.camOff) return "off";
        return parts_.camMode == dyno::kCamAngle ? Format("%d°", dyno::CamAngle(parts_, map_, column)) : parts_.camMode == dyno::kCamLift ? Format("Big cam from %d rpm", dyno::Changeover(parts_, map_))
               : column ? Format("Back at %d rpm", span.off) : Format("Forward at %d rpm", span.on);
    }
    if (row == kGears) return Format("%d%%", 100 - map_.gearCut[size_t(std::clamp(column, 0, 5))]);
    if (row == kLaunch) return column == 1 ? map_.launch100 ? Format("%d rpm", map_.launch100 * 100) : std::string("not set") : (column == 0 ? map_.launch : map_.flatShift) ? "On" : "Off";
    static constexpr const char* kAntilag[] = {"Off", "Light", "Rally"};
    switch (column) {
    case 0: return Format("%d rpm", RevLimit());
    case 1: return map_.hardCut ? "Hard cut" : "Soft cut";
    case 2: return !dyno::Overrun(map_) ? std::string("Off") : parts_.diesel ? Format("Level %d", dyno::PostLevel(dyno::Overrun(map_))) : Format("%d° late", dyno::Overrun(map_));
    case 3: return kAntilag[map_.antilag];
    default: return map_.camOff ? "Off" : "On";
    }
}

void DynoVisit::DrawList(Canvas& c) const {
    const bool active = screen_ == kList && !listButtons_;
    const auto steps = Guide();
    Panel(c, kX, kY, kListW, kH, active);
    c.Text(kS, kX + 16, kY + 8, "Maps", kText);
    int y = kY + 36;
    for (int i = 0; i < int(entries_.size()); i++) {
        const auto& e = entries_[size_t(i)];
        if (e.table == -2) { y += 3, c.Text(kS, kX + 16, y, e.name, kMain), y += 27; continue; }
        const bool selected = i == entry_, lit = selected && active;
        if (selected) c.Box(kX + 10, y - 1, kListW - 20, 28, lit ? kMain : kPanel);
        if (selected && !lit) c.Box(kX + 10, y - 1, 4, 28, kMain);
        if (tutorial_) for (const auto& s : steps) if (s.row >= 0 && s.state != kDone && (e.table >= 0 ? s.table == e.table : s.table < 0 && s.row == e.row && e.first == 0)) c.Arc(kX + 20, y + 13, 0, 5, -181, 181, s.state == kTrouble ? kBad : lit ? kBack : kWarn);
        c.Text(kS, kX + 30, y, e.name, lit ? kBack : kText);
        int x = kX + kListW - 18;
        if (e.table >= 0) {
            if (const size_t bad = trouble_[size_t(e.table)].size()) c.Box(x - 26, y + 1, 26, 24, kBad), c.Text(kS, x - 13, y, std::to_string(bad), kBack, 1), x -= 34;
            if (map_.tables && map_.tables->cells[size_t(e.table)] != base_.cells[size_t(e.table)]) c.Text(kS, x, y, "*", lit ? kBack : kMain, 2);
        }
        y += 27;
    }
    c.Box(kX + 14, kY + kH - 62, kListW - 28, 1, kLine);
    c.Text(kS, kX + 16, kY + kH - 58, "*", kMain), c.Text(kS, kX + 42, kY + kH - 58, "not the base map", kDim);
    c.Box(kX + 14, kY + kH - 28, 20, 20, kBad), c.Text(kS, kX + 42, kY + kH - 31, "cells in trouble", kDim);
}

void DynoVisit::DrawPower(Canvas& c, int x, int y, int w, int h, const DynoFrame& frame) const {
    Panel(c, x, y, w, h);
    const bool pulling = frame.reveal < 1;
    double top = 100;
    for (const auto* curve : {&run_.cold, &previous_.cold}) for (const auto& p : *curve) top = std::max({top, gt2::PowerShown(p.power), gt2::TorqueShown(p.torqueNm)});
    top = std::ceil(top * 1.05 / 100) * 100;
    const int gx = x + 56, gy = y + 16, gw = w - 220, gh = h - 48;
    const double first = 1500, last = run_.cold.empty() ? 7000 : run_.cold.back().rpm + 100;
    const auto X = [&](double rpm) { return gx + (rpm - first) / (last - first) * gw; };
    const auto Y = [&](double v) { return gy + gh - v / top * gh; };
    for (int k = 0; k <= 2; k++) c.Box(gx, int(Y(top * k / 2)), gw, 1, kLine), c.Text(kS, gx - 6, int(Y(top * k / 2)) - 13, Format("%.0f", top * k / 2), kDim, 2);
    for (int rpm = 2000, step = last > 9000 ? 3000 : last > 6000 ? 2000 : 1000; rpm < last - 300; rpm += step) c.Text(kS, int(X(rpm)), gy + gh + 2, std::to_string(rpm), kDim, 1);
    const auto plot = [&](const DynoRun& run, double end, uint32_t nm, uint32_t hp, double width) {
        for (size_t i = 1; i < run.cold.size() && run.cold[i].rpm <= std::min(end, last); i++) {
            const auto &a = run.cold[i - 1], &b = run.cold[i];
            c.Line(X(a.rpm), Y(gt2::TorqueShown(a.torqueNm)), X(b.rpm), Y(gt2::TorqueShown(b.torqueNm)), nm, width), c.Line(X(a.rpm), Y(gt2::PowerShown(a.power)), X(b.rpm), Y(gt2::PowerShown(b.power)), hp, width);
        }
    };
    if (hasPrevious_) plot(previous_, last, Grey(84), Grey(118), 2);
    plot(run_, pulling ? frame.rpm : last, kSteel, kMain, 3);
    const Held held = Holding();
    const DynoLive now = Live(frame.rpm);
    if (held.on) c.Arc(X(std::min(held.rpm, last)), Y(gt2::TorqueShown(held.torqueNm)), 0, 6, -181, 181, kSteel), c.Arc(X(std::min(held.rpm, last)), Y(gt2::PowerShown(held.power)), 0, 6, -181, 181, kMain);
    const double hp = held.on ? held.power : pulling ? now.power : run_.peakPower, nm = held.on ? held.torqueNm : pulling ? now.torqueNm : run_.peakTorque;
    c.Text(kM, x + w - 16, y + 10, Format("%.0f %s", gt2::PowerShown(hp), gt2::PowerWordUp()), kMain, 2), c.Text(kM, x + w - 16, y + 50, Format("%.0f %s", gt2::TorqueShown(nm), gt2::TorqueWord()), kSteel, 2);
    c.Text(kS, x + w - 16, y + 100, held.on ? Format("%.0f rpm", held.rpm) : pulling ? Format("%d rpm", int(frame.rpm / 10) * 10) : PotentialText(), kText, 2);
}

void DynoVisit::DrawReadings(Canvas& c, int x, int y, int w, int h, const DynoFrame& frame) const {
    Panel(c, x, y, w, h);
    const Held held = Holding();
    if (showDrive_ && !held.on) {
        const int table = std::max(0, OpenTable());
        const bool one = screen_ == kTable && OpenTable() >= 0;
        dyno::LogCell sum;
        for (const auto& cell : drivenLog_->load) sum.Add(cell);
        if (one) sum = logged_[size_t(table)][size_t(cellRow_ * kColumns + cellColumn_)];
        c.Text(kS, x + 16, y + 8, one ? "Last drive, in this cell" : "Last drive, all of it", kMain);
        const auto line = [&](int i, const char* name, const std::string& value, uint32_t colour) { c.Text(kS, x + 16, y + 40 + i * 32, name, kDim), c.Text(kS, x + w - 18, y + 40 + i * 32, value, colour, 2); };
        if (!sum.frames) { c.Text(kS, x + 16, y + 40, "The engine never ran here.", kDim); return; }
        const double seconds = sum.Seconds();
        line(0, "Time on the throttle", seconds < 60 ? Format("%.1f s", seconds) : Format("%d min %02d s", int(seconds) / 60, int(seconds) % 60), kText);
        line(1, one ? parts_.diesel ? "AFR" : "AFR and worst knock" : parts_.diesel ? "Hottest exhaust" : "Worst knock", one ? parts_.diesel ? Format("%.1f", sum.Afr()) : sum.knock > 0 ? Format("%.1f   %.1f°", sum.Afr(), sum.knock) : Format("%.1f   none", sum.Afr()) : parts_.diesel ? Format("%.0f %s", gt2::HeatShown(sum.egt), gt2::HeatWord()) : sum.knock > 0 ? Format("%.1f°", sum.knock) : "none", !parts_.diesel && sum.knock > 0 ? kBad : kText);
        if (one || !parts_.diesel) line(2, "Hottest exhaust", Format("%.0f %s", gt2::HeatShown(sum.egt), gt2::HeatWord()), sum.egt > 980 ? kBad : sum.egt > dyno::kWarmExhaust ? kWarn : kGood);
        return;
    }
    dyno::Reading z;
    std::string title;
    double load = 0;
    if (held.on) z = held.now, load = held.load, title = "LIVE";
    else { // the worst of the pull, or the place it is at
        const bool pulling = frame.reveal < 1;
        double worst = -1;
        int rpm = 0;
        for (const auto& [zone, kpa] : trace_) {
            const int here = int((2500 + 1000 * zone) * parts_.revScale100 / 100);
            const auto r = dyno::Read(parts_, pulled_, here, dyno::RaceHeat(pulled_));
            const double bad = pulling ? -std::abs(here - frame.rpm) + 1e6 : parts_.diesel ? 40 - r.afr : 10 * r.knock + (here == int((2500 + 3000) * parts_.revScale100 / 100) ? .01 : 0) + r.exhaustTemp / 1e5;
            if (bad > worst) worst = bad, z = r, rpm = here, load = kpa;
        }
        title = Format(pulling ? "At %d rpm" : parts_.diesel ? "Last pull, richest at %d rpm" : "Last pull, worst at %d rpm", (rpm + 25) / 50 * 50);
    }
    if (held.on) c.Round(x + 12, y + 7, 64, 28, 6, int(frame.turn * 2) % 2 ? kBad : Mix(kBad, kBack, .3)), c.Text(kS, x + 44, y + 8, title, kBack, 1), c.Text(kS, x + 90, y + 8, held.reached ? "held at this cell" : "all the turbo can do here", held.reached ? kText : kWarn);
    else c.Text(kS, x + 16, y + 8, title, kText);
    const auto cell = [&](int i, const char* name, const std::string& value, uint32_t colour) {
        const int cx = x + 16 + i % 2 * 200, cy = y + 40 + i / 2 * 32;
        c.Text(kS, cx, cy, name, kDim), c.Text(kS, cx + 178, cy, value, colour, 2);
    };
    const uint32_t afr = parts_.diesel ? z.afr < 15.4 ? kBad : z.afr < dyno::kRichDiesel ? kWarn : kGood : z.afr > 14.9 || (z.afr > 14 && load > 100) ? kBad : z.afr < dyno::kRichAfr || (z.afr > dyno::kLeanAfr && load > 100) ? kWarn : kGood;
    cell(0, "Load", Format("%.0f mbar", load * 10), kText);
    cell(1, "AFR", Format("%.1f", z.afr), afr);
    if (parts_.diesel) cell(2, "Smoke", z.afr < 15.4 ? "black" : z.afr < dyno::kRichDiesel ? "grey" : "none", afr);
    else cell(2, "Knock", z.knock <= dyno::kKnockShown ? "none" : Format("%.1f°", z.knock), z.knock <= dyno::kKnockShown ? kGood : z.knock < 2.5 ? kWarn : kBad);
    cell(3, "EGT", Format("%.0f %s", gt2::HeatShown(z.exhaustTemp), gt2::HeatWord()), z.exhaustTemp > 980 ? kBad : z.exhaustTemp > dyno::kWarmExhaust ? kWarn : kGood);
    cell(4, "Boost", parts_.Turbo() ? Format(gt2::psi ? "%.1f %s" : "%.2f %s", gt2::BoostShown(z.boost), gt2::BoostWord()) : "no turbo", kText);
    cell(5, "Injectors", Format("%.0f%%", std::min(1.0, z.injectorDuty) * 100), z.injectorDuty > 1 ? kBad : z.injectorDuty > dyno::kBusyInjectors ? kWarn : kGood);
}

void DynoVisit::DrawTable(Canvas& c, const DynoFrame& frame) const {
    const auto* e = Opened();
    const bool open = screen_ == kTable;
    constexpr int kWinH = 68 + 12 * kPitch + 10;
    Panel(c, kWinX, kY, kWinW, kWinH, open);
    if (e->table < 0 || !open || surface_) { // the preview, a surface or the few cells of a small map
        c.Text(kM, kWinX + 20, kY + 10, e->name, kText);
        if (e->table >= 0) {
            const auto t = dyno::Table(e->table);
            const auto about = About(t, parts_.diesel);
            c.Text(kS, kWinX + 20, kY + 54, about[0], kDim);
            const int here = tutorial_ ? StepHere() : -1;
            const auto steps = Guide();
            if (here < 0) c.Text(kS, kWinX + 20, kY + 82, about[1], kDim);
            else c.Text(kS, kWinX + 20, kY + 82, steps[size_t(here)].now, steps[size_t(here)].state == kTrouble ? kBad : steps[size_t(here)].state == kTodo ? kWarn : kGood);
            const auto& cells = map_.tables->cells[size_t(t)];
            Surface(c, cells, kWinX + 110, kY + 96, 680, 286);
            c.Text(kS, kWinX + 460, kY + 372, "rpm", kDim, 1);
            if (cells.size() > size_t(kColumns)) c.Text(kS, kWinX + 40, kY + 300, ByPedal(t) ? "pedal, %" : "load, mbar", kDim);
            c.Text(kS, kWinX + kWinW - 20, kY + 16, Format("%d x %d", kColumns, int(cells.size()) / kColumns), kDim, 2);
            if (const size_t bad = trouble_[size_t(t)].size()) c.Text(kS, kWinX + kWinW - 20, kY + 366, Format("%s in %d cell%s", t == dyno::kSparkTable ? "Knock" : t == dyno::kBoostTable ? "Misfires" : parts_.diesel ? "Smoke" : "Trouble", int(bad), bad == 1 ? "" : "s"), kBad, 2);
            return;
        }
        c.Text(kS, kWinX + 20, kY + 54, e->about, kDim);
        if (const int here = StepHere(); tutorial_ && here >= 0) { // what the coach says about it
            const auto step = Guide()[size_t(here)];
            c.Text(kS, kWinX + 20, kY + 82, Changed() ? "Changed. {Start} pulls again: did it get better?" : step.now, Changed() || step.state == kTodo ? kWarn : step.state == kTrouble ? kBad : kGood);
            for (size_t k = 0; k < step.lines.size() && e->row != kLaunch && e->row != kGears; k++) c.Text(kS, kWinX + 20, kY + 250 + int(k) * 32, step.lines[k], kText); // those two have their own notes below
        }
        const int gap = 14, w = std::min(300, (kWinW - 40 - gap * (e->count - 1)) / e->count);
        for (int i = 0; i < e->count; i++) {
            const bool selected = open && column_ == e->first + i;
            const int x = kWinX + 20 + i * (w + gap), y = kY + 160;
            if (e->row == kCams && parts_.camMode == dyno::kCamAngle) c.Text(kS, x + w / 2, y - 32, Format("%d rpm", parts_.ZoneRpm(i)), kDim, 1);
            if (e->row == kGears) c.Text(kS, x + w / 2, y - 32, Format("Gear %d", i + 1), kDim, 1);
            c.Box(x, y, w, 60, selected ? kMain : kPanel);
            c.Text(kS, x + w / 2, y + 17, CellText(e->row, e->first + i), selected ? kBack : kText, 1);
        }
        static constexpr const char* kMore[3][4] = {{"Too low: the engine bogs down. Too high: the wheels spin and the clutch wears.", "Start near the revs where the torque comes in, then change it 500 rpm at a time.",
                                                     "It lets go when the car has caught up with the wheels.", "It works on every map. The rollers can't show it: try it on the track."},
                                                    {"Without it the throttle closes for every shift and a turbo loses its boost.", "With it the revs drop faster and the shift is shorter.", "It works on every map. The rollers can't show it: try it on the track.", ""},
                                                    {"Wheelspin in first or second gear: take 20 to 40% out there.", "100% is what the Requested boost table asks for.", "It works on every map. The rollers can't show it: try it on the track.", ""}};
        if (e->row == kLaunch || e->row == kGears) for (int k = 0; k < 4; k++) c.Text(kS, kWinX + 20, kY + 250 + k * 32, kMore[e->row == kGears ? 2 : e->first == 2 ? 1 : 0][k], kText);
        return;
    }
    const auto t = dyno::Table(e->table);
    const auto rows = dyno::TableRows(parts_, t);
    const auto& cells = map_.tables->cells[size_t(t)];
    const auto& bad = trouble_[size_t(t)];
    const int R = int(rows.size()), left = kWinX + 74, cw = (kWinW - 86) / kColumns, top = kY + 68;
    c.Round(kWinX + 3, kY + 3, kWinW - 6, 34, 11, kPanel);
    c.Text(kS, kWinX + 16, kY + 7, std::string(e->name) + ", " + Unit(t, parts_.diesel), kText), c.Text(kS, kWinX + kWinW - 16, kY + 7, Format("%d x %d", kColumns, R), kDim, 2);
    c.Text(kS, kWinX + 66, kY + 40, R == 1 ? "rpm" : ByPedal(t) ? "% rpm" : "mbar", kDim, 2);
    const int r0 = std::min(cellRow_, markRow_), r1 = std::max(cellRow_, markRow_), c0 = std::min(cellColumn_, markColumn_), c1 = std::max(cellColumn_, markColumn_);
    for (int k = 0; k < kColumns; k++) c.Text(kS, left + k * cw + cw / 2, kY + 40, std::to_string(dyno::ZoneSpeed(parts_, dyno::ColumnZone(k))), k >= c0 && k <= c1 ? kMain : kDim, 1);
    const auto X = [&](double zone) { return left + (zone + 1.5) * 2 * cw + cw / 2.; };
    const auto Y = [&](double v) {
        if (R == 1) return top + kPitch / 2.;
        size_t r = 0;
        while (r + 2 < rows.size() && v < rows[r + 1]) r++;
        return top + (double(r) + std::clamp((rows[r] - v) / (rows[r] - rows[r + 1]), 0.0, 1.0)) * kPitch + kPitch / 2.;
    };
    std::vector<std::array<double, 2>> path;
    for (const auto& [zone, load] : trace_) if (frame.reveal >= 1 || (2500 + 1000 * zone) * parts_.revScale100 / 100 <= frame.rpm) path.push_back({X(zone), Y(ByPedal(t) ? 100 : load)});
    std::vector<uint8_t> passed(cells.size());
    constexpr uint32_t kRan = page::Rgb(184, 232, 228);
    const auto shade = [&](int cell) { // the longer the engine ran there, the stronger
        if (showDrive_) { const double s = logged_[size_t(t)][size_t(cell)].Seconds(); return s <= 0 ? Grey(34) : Mix(Grey(34), kRan, .5 + .5 * std::min(1.0, std::sqrt(s / 8))); }
        return passed[size_t(cell)] ? kRan : Grey(34);
    };
    for (const auto& p : path) {
        const int k = std::clamp(int((p[0] - left) / cw), 0, kColumns - 1), r = std::clamp(int((p[1] - top) / kPitch), 0, R - 1);
        passed[size_t(r * kColumns + k)] = 1;
    }
    const auto troubled = [&](int cell) { return (showDrive_ || frame.reveal >= 1) && std::find(bad.begin(), bad.end(), cell) != bad.end(); };
    for (int r = 0; r < R; r++) {
        if (R > 1) c.Text(kS, kWinX + 66, top + r * kPitch, std::to_string(rows[size_t(r)] * (ByPedal(t) ? 1 : 10)), r >= r0 && r <= r1 ? kMain : kDim, 2);
        for (int k = 0; k < kColumns; k++) {
            const int cell = r * kColumns + k;
            const bool selected = r >= r0 && r <= r1 && k >= c0 && k <= c1;
            c.Box(left + k * cw, top + r * kPitch, cw - 2, kPitch - 2, troubled(cell) ? kBad : selected ? Mix(kBack, kMain, .45) : shade(cell));
        }
    }
    if (R > 1 && !ByPedal(t)) for (size_t i = 1; i < path.size(); i++) c.Line(path[i - 1][0], path[i - 1][1], path[i][0], path[i][1], Grey(170), 2);
    const auto& base = base_.cells[size_t(t)];
    for (int cell = 0; cell < int(cells.size()); cell++) {
        const int now = cells[size_t(cell)], was = base[size_t(cell)];
        c.Text(kS, left + cell % kColumns * cw + cw / 2 - 1, top + cell / kColumns * kPitch - 1, CellValue(t, now), troubled(cell) ? kBack : now > was ? kWarn : now < was ? kSteel : kText, 1);
    }
    if (tutorial_ && !showDrive_ && frame.reveal >= 1) for (int r = 0; r < R; r++) for (int k = 0; k < kColumns; k++) { // which way the cells on the path should go
        if (!OnPath(r, k)) continue;
        const auto tip = TipOf(r, k);
        const int ax = left + k * cw + 2, ay = top + r * kPitch + 8;
        for (int j = 0; j < 7 && tip.way; j++) { const int half = tip.way > 0 ? j : 6 - j; c.Box(ax + 4 - half * 2 / 3, ay + j, half * 4 / 3 + 1, 1, troubled(r * kColumns + k) ? kBack : tip.way > 0 ? kGood : tip.state == kTrouble ? kBad : kWarn); }
    }
    c.Frame(left + c0 * cw - 3, top + r0 * kPitch - 3, (c1 - c0 + 1) * cw + 4, (r1 - r0 + 1) * kPitch + 4, kMain, 3);
    if (const Held held = Holding(); held.on) { // where the engine is, a ring around the cell the dyno brake holds
        const double x = X(HeldZone()), y = R == 1 || ByPedal(t) ? top + cellRow_ * kPitch + kPitch / 2. : Y(held.load);
        c.Arc(x, y, 17, 20, -181, 181, kText);
    }
    if (R < 9) {
        const auto about = About(t, parts_.diesel);
        c.Text(kS, kWinX + 20, top + R * kPitch + 16, about[0], kDim), c.Text(kS, kWinX + 20, top + R * kPitch + 44, about[1], kDim);
    }
}

void DynoVisit::DrawAdvanced(Canvas& c, int money, const DynoFrame& frame) const {
    DynoHeader(c, name_, money, tutorial_ ? "{View} next step   {R3} tutorial: on" : "{R3} tutorial: off");
    if (tutorial_ && screen_ == kTable && OpenTable() >= 0) DrawCellCoach(c, kX, kY, kListW, kH);
    else DrawList(c);
    DrawTable(c, frame);
    constexpr int kLow = kY + 68 + 12 * kPitch + 20, kLowH = kY + kH - kLow;
    DrawPower(c, kWinX, kLow, 500, kLowH, frame), DrawReadings(c, kWinX + 510, kLow, 410, kLowH, frame);
}

} // namespace gt2game
