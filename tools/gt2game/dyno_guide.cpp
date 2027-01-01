// The dyno's coach, a part of the tuning pages: the order an engine is tuned in, what the last pull says about this car, and in an open
// table what the cell under the cursor does and which way it should go.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "dyno_page.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;
namespace {
template <class... A> std::string Phrase(const char* f, A... a) {
    char buffer[260];
    std::snprintf(buffer, sizeof buffer, f, a...);
    return buffer;
}
} // namespace

std::vector<DynoVisit::GuideStep> DynoVisit::Guide() const {
    std::vector<GuideStep> steps;
    const bool diesel = parts_.diesel, carb = parts_.carburettor, turbo = parts_.Turbo();
    // Judged on the player's full map: Normal and Eco hold power back on purpose.
    const dyno::Map full = dyno::WithoutSmoke(pulled_);
    std::array<dyno::Reading, dyno::kZones> z{};
    for (size_t i = 0; i < z.size(); i++) z[i] = dyno::Read(parts_, full, parts_.ZoneRpm(int(i)), dyno::RaceHeat(full));
    const auto rpm = [&](size_t i) { return parts_.ZoneRpm(int(i)); };
    if (!parts_.computer) {
        steps.push_back({"Get an ECU", {"The factory ECU is locked. You can pull and look, but not change anything.", "Fit an aftermarket ECU in the Tuning Shop, under Electronics."}, "The factory map cannot be changed.", kTodo, -1, 0});
        return steps;
    }
    size_t rich = 0, lean = 0, knock = 0, hot = 0, busy = 0;
    double most = 0, misfire = 0;
    for (size_t i = 0; i < z.size(); i++) {
        if (z[i].afr < z[rich].afr) rich = i;
        if (z[i].afr > z[lean].afr) lean = i;
        if (z[i].knock > z[knock].knock) knock = i;
        if (z[i].exhaustTemp > z[hot].exhaustTemp) hot = i;
        if (z[i].injectorDuty > z[busy].injectorDuty) busy = i;
        most = std::max(most, z[i].boost), misfire = std::max(misfire, z[i].misfire);
    }
    // Where two degrees more or less would make torque, without knock.
    std::string early, late;
    int earlyAt = -1, lateAt = -1;
    const double heat = dyno::RaceHeat(full);
    for (size_t i = 0; i < z.size(); i++) for (const int by : {2, -2}) {
        dyno::Map m = full;
        (carb ? m.distributor : m.ignition[i]) += by;
        const auto was = dyno::Read(parts_, full, rpm(i), heat), now = dyno::Read(parts_, m, rpm(i), heat);
        if (now.knock <= dyno::kKnockShown && now.multiplier > was.multiplier * 1.003) { if (int& at = by > 0 ? earlyAt : lateAt; at < 0) at = int(i); (by > 0 ? early : late) += (by > 0 ? early : late).empty() ? std::to_string(rpm(i)) : ", " + std::to_string(rpm(i)); }
    }

    steps.push_back({"Pull and read", {"Every step starts and ends with a pull. Change one thing, pull, compare with the grey curve.", "If power went up and nothing is red, keep it. If not, put it back.",
                                       diesel ? "Look at the smoke first, then the exhaust temperature, then the power." : "Look at the knock first, then the AFR, then the exhaust temperature. Power comes last."},
                     Phrase(pulled_.mode == dyno::kEco ? "%.0f %s at %d rpm, %.0f Nm at %d rpm. This is Eco: change Normal, it follows." : pulled_.sets && pulled_.mode == dyno::kAggressive ? "%.0f %s at %d rpm, %.0f Nm at %d rpm. This is Aggressive: strong, but it cooks the engine. A clean Advanced map does not." : pulled_.hold ? "%.0f %s at %d rpm, %.0f Nm at %d rpm. Simple stops at 90%%, Advanced has the rest." : "%.0f %s at %d rpm, %.0f Nm at %d rpm.", gt2::PowerShown(run_.peakPower), gt2::PowerWordUp(), run_.powerRpm, run_.peakTorque, run_.torqueRpm), kDone, -1, 0});

    GuideStep fuel;
    if (diesel) {
        fuel = {"Fuel", {"A diesel makes torque with fuel, as long as there is air to burn it. AFR 17.6 is about the best.", "Below 16.5 the rest only leaves as smoke and heats the exhaust.",
                         Advanced() ? "Auto AFR sets the smoke limiter for you. Then see if the torque limiter or the fuel quantity is in the way." : "Add fuel where the AFR is high, take some out where it smokes."}, "", kDone, kFuel, dyno::kMixtureTable};
        if (z[busy].injectorDuty > 1) fuel.zone = int(busy), fuel.now = Phrase("The injectors are at their limit at %d rpm. Less boost, or bigger ones from Fuel.", rpm(busy)), fuel.state = kTrouble;
        else if (z[rich].afr < dyno::kRichDiesel) fuel.zone = int(rich), fuel.now = Phrase("AFR %.1f at %d rpm: smoke. Take fuel out there.", z[rich].afr, rpm(rich)), fuel.state = z[rich].afr < 15.4 ? kTrouble : kTodo;
        else if (z[lean].afr > 18.6) fuel.zone = int(lean), fuel.now = Phrase("AFR %.1f at %d rpm: there is air left for more fuel.", z[lean].afr, rpm(lean)), fuel.state = kTodo;
        else fuel.now = Phrase("AFR %.1f to %.1f: clean, and close to the best.", z[rich].afr, z[lean].afr);
    } else {
        fuel = {"Fuel", {turbo ? "Get the mixture safe before you ask for power. Flat out aim for AFR 11.8 to 12.6." : "Flat out an engine without a turbo likes AFR 12.4 to 13.0.", "Richer (a lower number) cools the engine and holds off knock, but too rich loses power. Leaner than 13.3 is hot.",
                         carb ? dyno::StockFuelling(parts_) ? "The mixture screw moves the whole range. Find the middle, it will not be perfect everywhere." : "First the main jet for the whole range, then the air jet for high revs."
                              : Advanced() ? "Auto AFR does this for you. By hand: change the grey cells in Target AFR, more load is richer." : "Add fuel in the zones that are lean, take some out where it is very rich."}, "", kDone, kFuel, dyno::kMixtureTable};
        if (z[busy].injectorDuty > 1) fuel.zone = int(busy), fuel.now = Phrase("Not enough fuel gets in at %d rpm. Less boost, or bigger injectors from Fuel.", rpm(busy)), fuel.state = kTrouble;
        else if (z[lean].afr > dyno::kLeanAfr + .05) fuel.zone = int(lean), fuel.now = Phrase("AFR %.1f at %d rpm: too lean. Add fuel there.", z[lean].afr, rpm(lean)), fuel.state = z[lean].afr > 14 ? kTrouble : kTodo;
        else if (z[rich].afr < dyno::kRichAfr - .05) fuel.zone = int(rich), fuel.now = Phrase("AFR %.1f at %d rpm: richer than it has to be. Power is left there.", z[rich].afr, rpm(rich)), fuel.state = kTodo;
        else fuel.now = Phrase("AFR %.1f to %.1f: good.", z[rich].afr, z[lean].afr);
        if (Advanced() && fuel.state == kDone && map_.tables) { // safe, but is it the best in every cell
            const auto& cells = map_.tables->cells[dyno::kMixtureTable];
            int off = 0;
            for (int i = 0; i < int(cells.size()); i++) off += OnPath(i / dyno::kColumns, i % dyno::kColumns, dyno::kMixtureTable) && (RoomFor(dyno::kMixtureTable, i / dyno::kColumns, i % dyno::kColumns) || cells[size_t(i)] - BestMixture(i / dyno::kColumns, i % dyno::kColumns) >= kMixtureOff);
            if (off) fuel.state = kTodo, fuel.now = Phrase("AFR %.1f to %.1f is safe, but %d %s can be better. Follow the arrows.", z[rich].afr, z[lean].afr, off, off == 1 ? "cell" : "cells");
        }
    }

    GuideStep boost{"Boost", {"More boost is more air, and that is where the big power is. Go up 0.1 bar at a time and pull after each.", diesel ? "More air also needs more fuel: go back to the fuel step after each change." : "More air needs less timing and a new look at the AFR. Never raise the boost while it knocks.",
                              diesel ? "Stop when the exhaust gets too hot or the torque no longer grows." : "Stop when it knocks however late the spark is, the injectors are full, or the exhaust gets too hot."}, "", kDone, kBoost, dyno::kBoostTable};
    if (turbo && parts_.springOnly) {
        boost.lines = {"This engine has no ECU. The spring of the wastegate holds the boost, and nothing here can change it.", "A Manual Boost Controller sits in the hose between the turbo and the wastegate: turn its screw and the boost goes up."};
        boost.now = Phrase("%.2f bar from the spring. Fit a Manual Boost Controller from Electronics to set it.", most), boost.state = kTodo;
    } else if (turbo) {
        const double limit = dyno::BoostLimit10(parts_) / 10.0;
        if (misfire > 1e-6) boost.now = "The spark is blown out. Fit stronger coils from Ignition, or lower the boost.", boost.state = kTrouble;
        else if (z[hot].exhaustTemp > 980) boost.zone = int(hot), boost.now = Phrase("Exhaust %.0f °C at %d rpm: too hot. Lower the boost there.", z[hot].exhaustTemp, rpm(hot)), boost.state = kTrouble;
        else if (parts_.clutchNm > 0 && run_.peakTorque > parts_.clutchNm) boost.now = Phrase("The clutch only holds %.0f Nm. Fit a stronger one, or lower the boost.", parts_.clutchNm), boost.state = kTrouble, boost.part = true;
        else if (most < limit - .15 && run_.percent < 97) boost.now = Phrase("%.2f bar at most, the kit can take %.1f bar. There is room if the rest stays green.", most, limit), boost.state = kTodo;
        else boost.now = Phrase("%.2f bar at most, the kit can take %.1f bar. Good.", most, limit);
    }

    GuideStep timing;
    if (diesel) timing = {"Injection timing", {"Earlier injection burns longer and gives more torque, up to a point. Past it the torque falls again.", "Too late is only heat: watch the exhaust temperature drop as you move it earlier.", "With more boost the best timing moves later."}, "", kDone, kIgnition, dyno::kSparkTable};
    else timing = {"Ignition", {turbo ? "The last and the finest step. Add 1 degree at a time, only when fuel and boost are settled." : "The finest step. Add 1 degree at a time, only when the fuel is settled.", "When it knocks, take 2 degrees out there. When more timing gives no more torque, stop, even without knock.",
                               carb ? "The distributor moves the whole range at once: the first place that knocks sets the limit." : Advanced() ? "Best done in Live: {Y} holds the engine at a cell. Add timing and watch torque and knock." : "Most engines knock first around the torque peak. High revs take more."}, "", kDone, kIgnition, dyno::kSparkTable};
    if (!diesel && z[knock].knock > dyno::kKnockShown) timing.zone = int(knock), timing.now = Phrase("Knock at %d rpm. Take 2 degrees out there.", rpm(knock)), timing.state = kTrouble;
    else if (const size_t red = Advanced() && !showDrive_ ? trouble_[dyno::kSparkTable].size() : 0; red && !diesel) timing.now = Phrase(red == 1 ? "It knocks in %d cell. Take 1° out of the red one." : "It knocks in %d cells. Take 1° out of the red ones.", int(red)), timing.state = kTrouble;
    else if (Advanced() && !diesel && map_.tables) {
        int room = 0;
        for (int i = 0; i < int(map_.tables->cells[dyno::kSparkTable].size()); i++) room += RoomFor(dyno::kSparkTable, i / dyno::kColumns, i % dyno::kColumns) > 0;
        if (room) timing.now = Phrase(room == 1 ? "%d cell takes 1° more without knock. Follow the arrow." : "%d cells take 1° more without knock. Follow the arrows.", room), timing.state = kTodo;
        else timing.now = "No knock, and as early as it can go.";
    }
    else if (!early.empty()) timing.zone = earlyAt, timing.now = "Earlier would give more torque at " + early + " rpm.", timing.state = kTodo;
    else if (!late.empty()) timing.zone = lateAt, timing.now = "Too early: later would give more torque at " + late + " rpm.", timing.state = kTodo;
    else timing.now = diesel ? "Close to the best everywhere." : "No knock, and as early as it helps.";

    if (diesel) {
        if (turbo) steps.push_back(boost);
        steps.push_back(fuel);
    } else {
        steps.push_back(fuel);
        if (turbo) steps.push_back(boost);
    }
    steps.push_back(timing);
    if (parts_.camMode && CamCells())
        steps.push_back({parts_.camName, {"Move the cams last, they change little once the rest is right.", parts_.camMode == dyno::kCamLift ? "The big cam should come in where the two curves cross. A dip means too late, a sudden drop too early." : "Forward helps low and middle revs, back helps high revs. The dashed curve is the engine without it.", "Bigger turbos and sharper cams move the best point."},
                         map_.camOff ? "Switched off: torque is left at low revs." : "On. Move it one step, pull, and keep what the curve likes.", map_.camOff ? kTodo : kDone, kCams, -1});
    {
        const int limit = RevLimit();
        double end = 0;
        for (const auto& p : run_.cold) if (p.rpm <= limit) end = p.power;
        const double share = run_.peakPower > 0 ? end / run_.peakPower : 1;
        const bool climbs = run_.powerRpm >= limit - 100;
        steps.push_back({"Rev limiter", {"Rev past the power peak, so the next gear lands where the engine is strong.", "Far past it you only wear the engine out. Around 90% of the peak power at the limiter is a good place.", "A soft cut is kinder to the engine, a hard cut is louder."},
                         climbs ? Phrase("The power still climbs at %d rpm. Try it higher, if it goes.", limit) : Phrase("%.0f%% of the peak power is left at %d rpm.%s", share * 100, limit, share < .8 ? " It can come down." : " Good."), climbs || share < .8 ? kTodo : kDone, kRevLimit, -1});
    }
    if (Advanced() && dyno::TablesFit(parts_)) {
        const bool cut = map_.gearCut != std::array<int, 6>{};
        steps.push_back({"Start and shifts", {"Launch control: start near the revs where the torque comes in. If the wheels spin, lower it. If the engine bogs down, raise it.",
                                              turbo ? "Boost by gear: take 20 to 40% out of the first gears if they only make smoke. Flat shift keeps the boost between the gears." : "Flat shift makes the shifts shorter, you never lift.",
                                              "The rollers can't show any of this. Drive, change one thing, drive again."},
                         Phrase("Launch %s, flat shift %s%s", map_.launch ? Phrase("%d rpm", map_.launch100 * 100).c_str() : "off", map_.flatShift ? "on" : "off", !turbo ? "." : cut ? ", less boost in some gears." : ", full boost in every gear."), kDone, kLaunch, -1});
    }
    steps.push_back({carb ? "Save and drive" : "Flash and drive", {diesel ? "Leave a little room: a race is hotter than a pull." : "Take 1 degree out if you race long: a race is hotter than a pull, and knock comes earlier.", Advanced() ? "Mark the cells you changed and smooth them with {LT} so the map has no steps." : "Neighbouring zones should not jump: a smooth map drives better.",
                                                         carb ? "Then save the setup and drive." : Advanced() ? "Then flash and drive. {Y} in the list of maps shows where the engine ran, and where it knocked." : "Then flash the ECU and drive. The knock and temperature lights tell you if you went too far."},
                     Dirty() ? carb ? "This setup is not saved yet." : "This map is not in the ECU yet." : "The car runs on this map.", Dirty() ? kTodo : kDone, -1, 0});
    return steps;
}


// ---- which step is next, and the way to it
bool DynoVisit::Changed() const { return !(dyno::Raced(map_, parts_) == pulled_); }

int DynoVisit::NextStep() const { // what is wrong, then what could be better, then a job for the shop; every step once until the next pull
    const auto steps = Guide();
    const int n = int(steps.size()), here = screen_ == kTable ? StepHere() : -1;
    const uint32_t seen = seen_ | (here >= 0 ? 1u << here : 0u);
    // Simple's map is full, or everything is in it; and Eco and Aggressive follow Normal: nothing to look for here.
    const bool full = pulled_.hold || run_.percent > 98.5 || (pulled_.sets && (pulled_.mode == dyno::kEco || pulled_.mode == dyno::kAggressive));
    for (const uint32_t skip : {seen, here >= 0 ? 1u << here : 0u, 0u}) { // all seen: from the start
        for (int i = 0; i < n; i++) if (const auto& s = steps[size_t(i)]; !(skip >> i & 1) && s.state == kTrouble && !s.part) return i;
        for (int i = 0; i < n; i++) if (const auto& s = steps[size_t(i)]; !(skip >> i & 1) && s.state == kTodo && s.row >= 0 && !full) return i;
        for (int i = 0; i < n; i++) if (const auto& s = steps[size_t(i)]; !(skip >> i & 1) && s.state == kTrouble) return i;
        for (int i = 0; i < n; i++) if (const auto& s = steps[size_t(i)]; !(skip >> i & 1) && s.state == kTodo && s.row < 0) return i;
    }
    return n - 1;
}

int DynoVisit::StepHere() const { // the one the cursor is on, -1 = none
    const auto steps = Guide();
    const bool tables = screen_ == kList || screen_ == kTable;
    if (OnButtons()) return -1;
    const Entry* e = tables ? Opened() : nullptr;
    if (tables && !e) return -1;
    for (size_t i = 0; i < steps.size(); i++) {
        const auto& s = steps[i];
        if (s.row < 0) continue;
        if (!tables ? s.row == row_ : e->table >= 0 ? s.table == e->table : s.table < 0 && s.row == e->row && e->first == 0) return int(i);
    }
    return -1;
}

void DynoVisit::GoOn() { // View: to the place the next step is about
    if (screen_ == kChooser) return;
    if (live_) ToggleLive();
    const bool tables = screen_ != kClassic;
    const auto button = [&](Button b) {
        if (tables) CloseMap(), listButtons_ = true;
        else row_ = kButtons;
        column_ = b;
    };
    if (Changed()) { button(kPull); return; }
    if (screen_ == kTable && OpenTable() >= 0 && NextCell()) return; // more to do in this table
    const auto steps = Guide();
    const int here = screen_ == kTable ? StepHere() : -1, at = NextStep();
    if (here >= 0) seen_ |= 1u << here;
    if (seen_ >> at & 1) seen_ = here >= 0 ? 1u << here : 0; // once around
    const auto& step = steps[size_t(at)];
    if (step.row < 0) { button(Dirty() ? kSave : kPull); return; }
    if (!tables) {
        row_ = step.row, column_ = step.zone >= 0 ? std::min(step.zone, LastColumn()) : 0;
        return;
    }
    for (size_t i = 0; i < entries_.size(); i++) {
        const auto& e = entries_[i];
        if (e.table == -2 || (step.table >= 0 ? e.table != step.table : e.table != -1 || e.row != step.row || e.first)) continue;
        CloseMap(), entry_ = int(i), listButtons_ = false, OpenMap();
        if (OpenTable() >= 0) cellRow_ = markRow_ = cellColumn_ = markColumn_ = 0;
        if (OpenTable() >= 0 && !NextCell()) { // nothing to change by one step: at least where the engine runs
            const int rows = int(map_.tables->cells[size_t(OpenTable())].size()) / dyno::kColumns;
            for (int k = 0; k < rows * dyno::kColumns; k++) {
                const int row = k % rows, column = (k / rows + (step.zone >= 0 ? step.zone * 2 + 3 : 7)) % dyno::kColumns;
                if (OnPath(row, column)) { cellRow_ = markRow_ = row, cellColumn_ = markColumn_ = column, TellCells(); break; }
            }
        }
        return;
    }
}

// ---- one cell of a table
int DynoVisit::BestMixture(int row, int column) const {
    if (!map_.tables || parts_.diesel) return 0;
    const auto& cells = map_.tables->cells[dyno::kMixtureTable];
    const size_t cell = size_t(row * dyno::kColumns + column);
    if (bestMixture_.size() != cells.size() || !(bestFor_ == map_)) bestFor_ = map_, bestMixture_.assign(cells.size(), 0);
    if (int& best = bestMixture_[cell]; !best) {
        dyno::Map m = map_;
        const auto t = std::make_shared<dyno::Tables>(*map_.tables);
        m.tables = t;
        const double load = dyno::TableRows(parts_, dyno::kMixtureTable)[size_t(row)], heat = dyno::RaceHeat(map_);
        double most = -1e9;
        for (int v = 114; v <= 133; v++) {
            t->cells[dyno::kMixtureTable][cell] = v;
            if (const double value = MixtureValue(dyno::ReadHeld(parts_, m, dyno::ColumnZone(column), load, heat)); value > most) most = value, best = v;
        }
    }
    return bestMixture_[cell];
}

bool DynoVisit::OnPath(int row, int column, int table) const { // did the engine run here in the last pull
    if (table < 0) table = OpenTable();
    if (table < 0) return false;
    const auto rows = dyno::TableRows(parts_, dyno::Table(table));
    const double zone = dyno::ColumnZone(column);
    if (trace_.empty() || zone > trace_.back()[0] + .25 || zone < trace_.front()[0] - .25) return false;
    if (rows.size() == 1) return true;
    if (table == dyno::kBoostTable || table == dyno::kFuelTable) return row == 0;
    double load = 0, off = 1e9;
    for (const auto& [z, kpa] : trace_) if (std::abs(z - zone) < off) off = std::abs(z - zone), load = kpa;
    // Between two rows both of them count.
    const double above = row ? rows[size_t(row) - 1] : 1e9, below = size_t(row) + 1 < rows.size() ? rows[size_t(row) + 1] : -1e9, own = rows[size_t(row)];
    return load < above && load > below && (std::abs(load - own) < .85 * (load > own ? above - own : own - below) || (row == 0 && load >= own));
}

dyno::Reading DynoVisit::HeldAt(dyno::Table t, int row, int column, int by, double aside) const {
    const double last = (RevLimit() * 100.0 / parts_.revScale100 - 2500) / 1000 - .02, zone = std::min(dyno::ColumnZone(column) + aside, last);
    dyno::Map m = map_;
    const auto changed = std::make_shared<dyno::Tables>(*map_.tables);
    int& v = changed->cells[size_t(t)][size_t(row * dyno::kColumns + column)];
    v = std::clamp(v + by, dyno::TableLimit(parts_, t, false), dyno::TableLimit(parts_, t, true));
    m.tables = changed;
    double load = t == dyno::kSparkTable || t == dyno::kMixtureTable ? std::min(double(dyno::TableRows(parts_, t)[size_t(row)]), dyno::MostLoad(parts_, zone)) : dyno::FullLoad(parts_, map_, zone);
    if (t == dyno::kBoostTable) load = std::min(100.0 + v, dyno::MostLoad(parts_, zone));
    const double most = !parts_.diesel ? 1e9 : std::min(dyno::TableAt(parts_, *changed, dyno::kFuelTable, zone, 100), dyno::TableAt(parts_, *changed, dyno::kTorqueTable, zone, 0)) / 10;
    return dyno::ReadHeld(parts_, m, zone, load, dyno::RaceHeat(map_), nullptr, most);
}

std::vector<dyno::Reading> DynoVisit::AlongPull(const dyno::Tables& tables) const { // the points FindTrouble looks at
    std::vector<dyno::Reading> out;
    dyno::Map map = map_;
    dyno::SetTables(map, parts_, tables); // works out what lies between the cells
    const dyno::Map raced = dyno::Raced(map, parts_);
    const double heat = dyno::RaceHeat(raced);
    for (int i = 5; i < dyno::kFinePoints; i++) {
        const double rpm = (2500 + 1000 * (-1.5 + i / 10.0)) * parts_.revScale100 / 100;
        if (rpm > RevLimit()) break;
        out.push_back(dyno::Read(parts_, raced, rpm, heat));
    }
    return out;
}

void DynoVisit::NewPlan() const {
    if (planFor_ == map_) return;
    planFor_ = map_, knockIn_.clear();
    for (auto& p : plan_) p.clear();
}

double DynoVisit::KnockIn(int row, int column) const {
    if (!map_.tables || parts_.diesel) return 0;
    NewPlan();
    if (knockIn_.empty()) {
        knockIn_.assign(map_.tables->cells[dyno::kSparkTable].size(), 0);
        const auto points = AlongPull(*map_.tables);
        const dyno::Map raced = dyno::Raced(map_, parts_);
        for (size_t i = 0; i < points.size(); i++) {
            const double zone = -1.5 + double(i + 5) / 10;
            double& at = knockIn_[size_t(CellNear(dyno::kSparkTable, zone, dyno::FullLoad(parts_, raced, zone)))];
            at = std::max(at, points[i].knock);
        }
    }
    return knockIn_[size_t(row * dyno::kColumns + column)];
}

int DynoVisit::RoomFor(dyno::Table t, int row, int column) const {
    if (!map_.tables || parts_.diesel || (t != dyno::kSparkTable && t != dyno::kMixtureTable && t != dyno::kBoostTable)) return 0;
    NewPlan();
    auto& plan = plan_[size_t(t)];
    const auto& cells = map_.tables->cells[size_t(t)];
    if (plan.empty()) {
        // One cell held on the rollers says there is room, but a pull runs between the cells, at full load: so each is tried in
        // a pull, together with those before it. Only what stays clean there gets an arrow.
        plan.assign(cells.size(), 0);
        dyno::Tables all = *map_.tables;
        const auto was = AlongPull(all);
        const int most = dyno::TableLimit(parts_, t, true);
        for (int k = 0; k < dyno::kColumns; k++)
            for (int r = 0; r < int(cells.size()) / dyno::kColumns; r++) {
                if (!OnPath(r, k, t)) continue;
                const size_t cell = size_t(r * dyno::kColumns + k);
                const auto now = HeldAt(t, r, k, 0);
                int by = 0, least = 1;
                if (t == dyno::kSparkTable) by = HeldAt(t, r, k, 1).multiplier > now.multiplier * 1.0015;
                else if (t == dyno::kMixtureTable) by = BestMixture(r, k) - cells[cell], least = kMixtureOff;
                else by = 100 + cells[cell] <= dyno::MostLoad(parts_, dyno::ColumnZone(k)) + 3 && HeldAt(t, r, k, 10).multiplier > now.multiplier ? 10 : 0, least = 5;
                by = std::min(by, most - cells[cell]);
                for (; by >= least; by -= t == dyno::kBoostTable ? 5 : 1) {
                    all.cells[size_t(t)][cell] = cells[cell] + by;
                    const auto then = AlongPull(all);
                    bool clean = then.size() == was.size();
                    for (size_t i = 0; clean && i < then.size(); i++) {
                        const auto worse = [&](double a, double b, double limit) { return a > limit && a > b + 1e-6; };
                        clean = !worse(then[i].knock, was[i].knock, dyno::kKnockShown - .1) && !worse(then[i].misfire, was[i].misfire, 1e-6) && !worse(then[i].injectorDuty, was[i].injectorDuty, 1) && !worse(then[i].exhaustTemp, was[i].exhaustTemp, 980) && !worse(then[i].afr, was[i].afr, dyno::kLeanAfr + .05);
                    }
                    if (clean) { plan[cell] = by; break; }
                    all.cells[size_t(t)][cell] = cells[cell];
                }
            }
    }
    return plan[size_t(row * dyno::kColumns + column)];
}

DynoVisit::CellTip DynoVisit::TipOf(int row, int column) const {
    CellTip tip;
    const int table = OpenTable();
    if (table < 0 || !map_.tables) return tip;
    const auto t = dyno::Table(table);
    const auto rows = dyno::TableRows(parts_, t);
    const size_t cell = size_t(row * dyno::kColumns + column);
    const bool diesel = parts_.diesel;
    const int step = t == dyno::kSparkTable || (t == dyno::kMixtureTable && !diesel) ? 1 : 5;
    const double own = dyno::ColumnZone(column), last = (RevLimit() * 100.0 / parts_.revScale100 - 2500) / 1000 - .02, zone = std::min(own, last);
    tip.path = OnPath(row, column);
    if (!tip.path) return tip;
    const auto at = [&](int by, double aside = 0) { return HeldAt(t, row, column, by * step, aside); };
    const auto now = at(0), up = at(1), down = at(-1);
    tip.now = now, tip.up = up, tip.down = down;
    tip.gain = now.multiplier > 0 ? (up.multiplier / now.multiplier - 1) * 100 : 0;
    const auto knocks = [&](const dyno::Reading& z) { return !diesel && z.knock > dyno::kKnockShown; };
    const auto until = [&](int by, auto&& good) { for (int n = 1; n <= 12; n++) if (good(at(by * n))) return n; return 0; };
    const auto say = [&](StepState state, int way, std::string text) { tip.state = state, tip.way = way, tip.text = std::move(text); };
    const char* unit = t == dyno::kSparkTable ? "°" : t == dyno::kBoostTable ? " bar" : diesel ? " mg" : " AFR";
    const auto amount = [&](int n) { return t == dyno::kSparkTable ? Phrase("%d°", n) : Phrase(t == dyno::kBoostTable ? "%.2f%s" : "%.1f%s", n * step / (t == dyno::kBoostTable ? 100.0 : 10.0), unit); };
    const auto times = [](int n) { return n == 1 ? std::string("once") : std::to_string(n) + " times"; };
    if (t == dyno::kSparkTable) {
        if (const double heard = KnockIn(row, column); heard > dyno::kKnockShown) { // in a pull, not in this cell alone: the engine runs between the cells
            dyno::Tables less = *map_.tables;
            int n = 0;
            for (int k = 1; k <= 6 && !n; k++) {
                less.cells[size_t(t)][cell]--;
                const auto points = AlongPull(less);
                double left = 0;
                for (size_t i = 0; i < points.size(); i++) if (const double z = -1.5 + double(i + 5) / 10; CellNear(t, z, dyno::FullLoad(parts_, map_, z)) == int(cell)) left = std::max(left, points[i].knock);
                if (left <= dyno::kKnockShown) n = k;
            }
            say(kTrouble, -1, n ? Phrase("Knock, %.1f°. Take %s out: {LB} ", heard, amount(n).c_str()) + times(n) + "." : Phrase("Knock, %.1f°. Take 1° out here and in the cells around it.", heard));
        }
        else if (diesel ? up.multiplier > now.multiplier * 1.0015 : RoomFor(t, row, column) > 0) say(kTodo, 1, diesel ? "Room for more. Add 1° and pull." : "Room for more, no knock yet. Add 1° and pull.");
        else if (down.multiplier > now.multiplier * 1.0015) say(kTodo, -1, "Too early: it costs torque. Take 1° out.");
        else say(kDone, 0, up.multiplier > now.multiplier * 1.0015 ? "Right on the edge of knock. Leave it." : "Best timing. More gives nothing.");
    } else if (t == dyno::kMixtureTable && !diesel) {
        if (now.injectorDuty > 1) say(kTrouble, 0, "The injectors are full. This number can't help: less boost or bigger ones.");
        else if (now.afr > dyno::kLeanAfr + .05) {
            const int n = until(-1, [&](const auto& z) { return z.afr <= dyno::kLeanAfr; });
            say(now.afr > 14 ? kTrouble : kTodo, -1, "Too lean, it runs hot. Lower is richer: {LB} " + times(std::max(n, 1)) + ".");
        } else if (now.afr < dyno::kRichAfr - .05) {
            const int n = until(1, [&](const auto& z) { return z.afr >= dyno::kRichAfr; });
            say(kTodo, 1, "Too rich, it drowns power. Higher is leaner: {RB} " + times(std::max(n, 1)) + ".");
        } else {
            const int best = BestMixture(row, column), was = map_.tables->cells[size_t(t)][cell], off = best - was;
            if (const int more = RoomFor(t, row, column)) say(kTodo, 1, Phrase("Best here is %.1f. Higher is leaner: {RB} ", (was + more) / 10.0) + times(more) + ".");
            else if (off >= kMixtureOff) say(kDone, 0, "Leaner would pull a bit more, but it would knock. Leave it.");
            else if (off <= -kMixtureOff) say(kTodo, -1, Phrase(knocks(now) ? "It knocks. Richer helps, %.1f is best: {LB} " : "Best here is %.1f. Lower is richer: {LB} ", best / 10.0) + times(-off) + ".");
            else say(kDone, 0, knocks(now) ? "The mixture is right. The knock comes from the ignition." : "Right on the best mixture.");
        }
    } else if (t == dyno::kBoostTable) {
        const double limit = dyno::TableLimit(parts_, t, true) / 100.0, asked = map_.tables->cells[size_t(t)][cell] / 100.0;
        if (now.misfire > 1e-6) say(kTrouble, -1, "The spark is blown out. Less boost, or stronger coils.");
        else if (now.injectorDuty > 1) say(kTrouble, -1, "More air than the injectors can feed. Take some out.");
        else if (now.exhaustTemp > 980) say(kTrouble, -1, Phrase("Exhaust %.0f °C, too hot. Take some out.", now.exhaustTemp));
        else if (knocks(now)) say(kTodo, 0, "It knocks here. Fix the ignition before you add boost.");
        else if (100 + asked * 100 > dyno::MostLoad(parts_, zone) + 3) say(kDone, 0, "The turbo can't make more at these revs.");
        else if (diesel ? asked < limit - .04 && up.multiplier > now.multiplier && up.exhaustTemp <= 980 : RoomFor(t, row, column) > 0) say(kTodo, 1, Phrase("Room for more. Add %.2f bar, then pull again.", diesel ? .1 : RoomFor(t, row, column) / 100.0));
        else say(kDone, 0, knocks(up) ? "More would knock with this timing." : "As much as is good for it.");
    } else { // a diesel's three: the smallest of them decides
        const double full = dyno::FullLoad(parts_, map_, zone);
        const double smoke = dyno::TableAt(parts_, *map_.tables, dyno::kMixtureTable, zone, full), pedal = dyno::TableAt(parts_, *map_.tables, dyno::kFuelTable, zone, 100), torque = dyno::TableAt(parts_, *map_.tables, dyno::kTorqueTable, zone, 0);
        const double mine = t == dyno::kMixtureTable ? smoke : t == dyno::kFuelTable ? pedal : torque, least = std::min({smoke, pedal, torque});
        const char* who = least == smoke ? "smoke limiter" : least == torque ? "torque limiter" : "fuel quantity";
        if (t == dyno::kMixtureTable && now.afr < dyno::kRichDiesel - .1) { // this is the table that keeps it clean, also when another one is lower now
            int n = 1;
            while (n < 80 && at(-n).afr < dyno::kRichDiesel) n++;
            say(now.afr < 15.4 ? kTrouble : kTodo, -1, Phrase("AFR %.1f: it smokes. Take this down to about %.1f mg.", now.afr, (map_.tables->cells[size_t(t)][cell] - n * step) / 10.0));
        } else if (mine > least + .5) say(kDone, 0, Phrase("Not in charge here: the %s holds the fuel back.", who));
        else if (now.injectorDuty > 1) say(kTrouble, 0, "The injectors are full. Less, or bigger ones.");
        else if (now.afr < dyno::kRichDiesel - .1) say(now.afr < 15.4 ? kTrouble : kTodo, -1, Phrase("AFR %.1f: it smokes. Take fuel out.", now.afr));
        else if (now.exhaustTemp > 980) say(kTrouble, -1, Phrase("Exhaust %.0f °C, too hot. Take fuel out.", now.exhaustTemp));
        else if (now.afr > 18.6) say(kTodo, 1, Phrase("AFR %.1f: air is left. Add fuel.", now.afr));
        else say(kDone, 0, Phrase("AFR %.1f: clean and strong.", now.afr));
    }
    return tip;
}

int DynoVisit::WantedCell() const { // the next one along the engine's path that wants to be changed, trouble first
    const int table = OpenTable();
    if (table < 0) return -1;
    const int rows = int(map_.tables->cells[size_t(table)].size()) / dyno::kColumns, all = rows * dyno::kColumns;
    const int here = cellColumn_ * rows + cellRow_;
    const bool onOne = OnPath(cellRow_, cellColumn_) && TipOf(cellRow_, cellColumn_).way; // from one to the next, and after the last one on to another map
    for (const auto wanted : {kTrouble, kTodo})
        for (int k = 1; k < (onOne ? all - here : all); k++) {
            const int at = (here + k) % all, row = at % rows, column = at / rows;
            if (!OnPath(row, column)) continue;
            if (const auto tip = TipOf(row, column); tip.state != wanted || !tip.way) continue;
            return at;
        }
    return -1;
}
bool DynoVisit::NextCell() {
    const int at = WantedCell();
    if (at < 0) return false;
    const int rows = int(map_.tables->cells[size_t(OpenTable())].size()) / dyno::kColumns;
    cellRow_ = markRow_ = at % rows, cellColumn_ = markColumn_ = at / rows;
    TellCells();
    return true;
}

// ---- on the pages
namespace {
constexpr uint32_t kStates[] = {kGood, kWarn, kBad};
int Wrapped(Canvas& c, int x, int y, int w, std::string_view text, uint32_t colour, int most = 99, int pitch = 26) { // returns the y after it
    text = gt2::lang::Tr(text);
    const auto& f = font::kSmall;
    std::string row, rest(text);
    int n = 0;
    const auto flush = [&] { if (!row.empty() && n++ < most) c.Text(f, x, y, row, colour), y += pitch; row.clear(); };
    while (!rest.empty()) {
        const size_t cut = rest.find(' ');
        const std::string word = rest.substr(0, cut);
        rest = cut == std::string::npos ? "" : rest.substr(cut + 1);
        if (!row.empty() && Canvas::Width(f, row + " " + word) > w) flush();
        row += (row.empty() ? "" : " ") + word;
    }
    flush();
    return y;
}
int Rows(int w, std::string_view text) { int n = 0; std::string row, rest(text); while (!rest.empty()) { const size_t cut = rest.find(' '); const std::string word = rest.substr(0, cut); rest = cut == std::string::npos ? "" : rest.substr(cut + 1); if (!row.empty() && Canvas::Width(font::kSmall, row + " " + word) > w) n++, row.clear(); row += (row.empty() ? "" : " ") + word; } return n + !row.empty(); }
} // namespace

void DynoVisit::DrawCellCoach(Canvas& c, int x, int y, int w, int h) const { // beside an open table, in the place of the list
    Panel(c, x, y, w, h);
    const auto& f = font::kSmall;
    const int table = OpenTable(), tx = x + 16, tw = w - 28;
    if (table < 0) return;
    const auto t = dyno::Table(table);
    const auto rows = dyno::TableRows(parts_, t);
    const auto tip = TipOf(cellRow_, cellColumn_);
    const bool pedal = t == dyno::kBoostTable || t == dyno::kFuelTable, changed = Changed();
    int ty = y + 8;
    c.Text(f, tx, ty, "This cell", kMain), ty += 28;
    const int rpm = dyno::ZoneSpeed(parts_, dyno::ColumnZone(cellColumn_));
    c.Text(f, tx, ty, rows.size() == 1 ? Phrase("%d rpm", rpm) : Phrase(pedal ? "%d rpm, pedal %d%%" : "%d rpm, %d mbar", rpm, rows[size_t(cellRow_)] * (pedal ? 1 : 10)), kText), ty += 28;
    if (!tip.path) ty = Wrapped(c, tx, ty, tw, "Flat out the engine never comes here. It only counts at part throttle.", kDim);
    else {
        ty = Wrapped(c, tx, ty, tw, tip.text, kStates[tip.state]) + 2;
        const char* what = t == dyno::kSparkTable ? "1° more" : t == dyno::kBoostTable ? "0.05 bar more" : t == dyno::kMixtureTable && !parts_.diesel ? "0.1 leaner" : "0.5 mg more";
        std::string effect = std::abs(tip.gain) < .05 ? Phrase("%s: same torque", what) : Phrase("%s: %+.1f%% torque", what, tip.gain);
        if (!parts_.diesel) effect += t == dyno::kSparkTable && tip.state == kTrouble && tip.up.knock <= dyno::kKnockShown ? ", more knock." : t == dyno::kSparkTable && tip.state == kDone && tip.gain > .15 && tip.up.knock <= dyno::kKnockShown ? ", but the pull knocks." : tip.up.knock > dyno::kKnockShown ? Phrase(", knock %.1f°.", tip.up.knock) : ", no knock.";
        else effect += std::abs(tip.up.afr - tip.now.afr) < .02 ? "." : Phrase(", AFR %.1f.", tip.up.afr);
        ty = Wrapped(c, tx, ty, tw, effect, kDim);
    }
    ty += 6, c.Box(x + 14, ty, w - 28, 1, kLine), ty += 6;
    c.Text(f, tx, ty, "The table", kMain), ty += 28;
    ty = Wrapped(c, tx, ty, tw, rows.size() == 1 ? "One number for each engine speed." : pedal ? "Across: engine speed. Down: the pedal, flat out is the top row." : parts_.Turbo() ? "Across: engine speed. Down: load. 1000 mbar is no boost, 2000 is 1 bar." : "Across: engine speed. Down: load. 1000 mbar is flat out.", kText);
    ty = Wrapped(c, tx, ty, tw, showDrive_ ? "Lighter cells: where you drove." : "Lighter cells: where the engine ran in the pull. Change those.", kText) + 2;
    const auto arrow = [&](int ax, int ay, bool up, uint32_t colour) { for (int k = 0; k < 8; k++) c.Box(ax + 6 - (up ? k : 7 - k) * 6 / 7, ay + k, (up ? k : 7 - k) * 12 / 7 + 1, 1, colour); };
    if (!showDrive_ && !changed && WantedCell() < 0 && !tip.way) c.Text(f, tx, ty, "No arrows: this table is right.", kGood), ty += 28;
    else arrow(tx, ty + 9, true, kGood), c.Text(f, tx + 20, ty, "add", kText), arrow(tx + 78, ty + 9, false, kWarn), c.Text(f, tx + 98, ty, "take out", kText), ty += 28;
    // What to do after this, at the foot.
    const auto steps = Guide();
    const int next = NextStep();
    const auto& step = steps[size_t(next)];
    const std::string todo = changed ? "Changed. {Start} pulls again, then look at power and knock." : tip.path && tip.way ? WantedCell() >= 0 ? "Change this cell, then {Start} pulls. {View} jumps to the next one." : "Change this cell, then {Start} pulls again." : WantedCell() >= 0 ? "{View} jumps to the next cell to change." : next == StepHere() ? step.now : step.row < 0 ? Dirty() ? "All done here. {X} back to the list and flash the ECU." : "All done. This map is in the ECU: drive." : "{View} goes to " + step.name + ". " + step.now;
    const int need = Rows(tw, gt2::lang::Tr(todo)) * 26 + 40;
    ty = std::max(ty + 4, y + h - need);
    c.Box(x + 14, ty, w - 28, 1, kLine), ty += 6;
    c.Text(f, tx, ty, "Next", kMain), ty += 28;
    Wrapped(c, tx, ty, tw, todo, changed ? kWarn : kText, std::max(1, (y + h - 4 - ty) / 26));
}

} // namespace gt2game
