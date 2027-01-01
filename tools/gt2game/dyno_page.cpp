#include "dyno_page.h"
#include "gt2formats/units.h"
#include "gt2formats/part_prices.h"

#include <algorithm>
#include <random>
#include <cmath>
#include <cstdio>
#include <limits>

#include "game/career/garage.h"
#include "game/sim/car_setup.h"
#include "game/sim/vtec.h"
#include "gt2formats/vtec.h"
#include "gt2formats/car_wear.h"

namespace gt2game {
namespace {
using namespace gt2;

template <class... A> std::string Format(const char* f, A... a) {
    char buffer[200];
    std::snprintf(buffer, sizeof buffer, f, a...);
    return buffer;
}
std::string Thousands(int v) {
    std::string s = std::to_string(v);
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), " ");
    return s;
}
double TorqueAt(const std::vector<DynoRun::Point>& curve, int rpm) {
    if (curve.empty()) return 0;
    if (rpm <= curve.front().rpm) return curve.front().torqueNm;
    for (size_t i = 1; i < curve.size(); i++)
        if (rpm <= curve[i].rpm) {
            const auto &a = curve[i - 1], &b = curve[i];
            return a.torqueNm + (b.torqueNm - a.torqueNm) * (rpm - a.rpm) / (b.rpm - a.rpm);
        }
    return curve.back().torqueNm;
}
double RaceKnock(const dyno::Parts& parts, const dyno::Map& map) {
    double worst = 0;
    for (int i = 0; i < dyno::kZones; i++) worst = std::max(worst, dyno::RaceKnock(parts, map, i));
    return worst;
}
double ColdKnock(const dyno::Parts& parts, const dyno::Map& map) {
    double worst = 0;
    for (int i = 0; i < dyno::kZones; i++) worst = std::max(worst, dyno::Read(parts, map, parts.ZoneRpm(i), 0).knock);
    return worst;
}
double MeanPower(const std::vector<DynoRun::Point>& curve, const dyno::Parts& parts) {
    double sum = 0;
    for (int i = 0; i < dyno::kZones; i++) sum += TorqueAt(curve, parts.ZoneRpm(i)) * parts.ZoneRpm(i);
    if (!parts.camMode || parts.camMode == dyno::kCamAngle) return sum;
    // The changeover works between the zones: every speed from the lowest one up counts.
    int n = 0;
    sum = 0;
    for (const auto& p : curve) if (p.rpm >= parts.ZoneRpm(0)) sum += p.power, n++;
    return n ? sum / n : 0;
}
} // namespace

DynoVisit::DynoVisit(const CarParamTables& tables, uint32_t carId, const CarConfig& config, std::string carName, std::function<double()> random)
    : tables_(tables), carId_(carId), config_(config), fresh_(config), name_(std::move(carName)), random_(std::move(random)), parts_(DynoPartsOf(tables, config)) {
    wear::Put(fresh_, {});
    {
        CarConfig copy = config;
        sim::CarParams record{};
        career::BuildMenuRecord(tables, copy, record);
        drive_ = record.driveType;
    }
    bool saved = false;
    map_ = dyno::CurrentMap(config.pad82, parts_, 1 + uint32_t(random_() * 2e9), &saved);
    const bool stale = saved && map_.parts && !dyno::SameParts(map_.parts, parts_) && !parts_.Mechanical(); // the map from before the last parts
    map_.parts = parts_.Key();
    stored_ = map_;
    drivenLog_ = dyno::datalog::Find(config.pad82);
    dyno::Clamp(map_, parts_);
    const bool fitted = parts_.carburettor && !map_.jets; // saved when every zone had a jet of its own
    if (fitted) dyno::FitJets(map_, parts_);
    // Up to v57 the dyno showed the knock of a cold pull only: maps that looked clean here knocked in the race. More than a
    // touch of it was visible, so that is the player's own choice and stays.
    const bool base = parts_.BoughtEcu() && !((parts_.original || parts_.carburettor || parts_.openEcu) && parts_.Stock());
    bool calmed = false;
    if (saved && (map_.sets || map_.tables)) {} // the ECU has what was flashed into it
    else if (saved ? ColdKnock(parts_, map_) <= 1 && RaceKnock(parts_, map_) > dyno::kKnockShown : base) calmed = dyno::TakeOutKnock(map_, parts_, !saved);
    // Saved as it is, the factory map of a stock engine would cook this very engine: only a typical one is safe with it.
    else if (!saved && parts_.computer && !parts_.factoryEcu && (parts_.original || !parts_.carburettor)) calmed = dyno::TakeOutKnock(map_, parts_, true);
    if (calmed && !dyno::Find(config.pad82)) stored_ = map_, calmed = false; // nothing of its own to correct yet
    if (stock_ = CatalogueCarConfig(tables, carId); stock_ && vtec::Marked(config)) vtec::Mark(tables, *stock_);
    if (stock_) stockShare_ = MeanPower(Curve(*stock_, nullptr, 1), parts_);
    best_ = dyno::BestCleanMap(parts_, map_.seed), dyno::SetIdealCams(best_, parts_), bestShare_ = MeanPower(Curve(fresh_, &best_, 1), parts_);
    if (parts_.springOnly) { // the spring's boost is not the best these parts can do: 100% is with a boost controller, so that fitting one takes nothing off the potential
        dyno::Parts set = parts_;
        set.springOnly = false;
        dyno::Map most = dyno::BestCleanMap(set, map_.seed);
        dyno::SetIdealCams(most, set);
        bestShare_ = std::max(bestShare_, MeanPower(Curve(fresh_, &most, 1), parts_));
        springBest_ = Percent(best_);
    }
    bool moved = false;
    if (dyno::ModesFit(parts_) && !map_.sets) {
        const bool same = map_ == stored_, lone = !map_.modes && !map_.tables;
        ThreeMaps(saved);
        moved = saved && lone && map_.mode == dyno::kAdvanced;
        if (same && !moved && (!saved || lone)) stored_ = map_; // it drives the same
    }
    if (stale && map_.sets) { // measured anew, it is still the same map
        const int mode = map_.mode;
        for (const int k : {int(dyno::kAdvanced), int(dyno::kNormal)}) if (k != dyno::kAdvanced || map_.sets->at[dyno::kAdvanced].tables) map_ = dyno::SetMode(map_, k), Stow();
        stored_ = map_ = dyno::SetMode(map_, mode);
    }
    column_ = kPull, row_ = kButtons;
    Pull();
    hasPrevious_ = false;
    message_ = !TiredParts().empty() ? WornText()
             : stale ? "New parts, old map: the ECU keeps what you flashed. Tune it or load a base map before you drive."
             : moved ? "This map is above 90%, so it is your Advanced map now. Simple stops at 90%. Flash the ECU to keep both."
             : calmed && !fitted ? parts_.carburettor ? "This setup knocked once the engine was hot, so it is a little safer now. Save it to keep it." : "This map knocked once the engine was hot, so it is a little safer now. Flash the ECU to keep it."
             : parts_.pump ? saved ? "The screws are where you left them. Turn one and pull again." : "No ECU here: a mechanical pump with its screws. Turn one and pull."
             : fitted ? "Your old settings became jets and one distributor setting. Save the setup to keep them."
             : parts_.computer ? saved ? parts_.carburettor ? "The curve of your saved setup. Change something and pull again." : "The curve of the map in the ECU. Change something and pull again."
                                       : parts_.openEcu && parts_.Stock() ? "This car comes with an open aftermarket ECU, mapped by its builder. It is ready to tune."
                                       : parts_.factoryEcu ? "The factory ECU of this car can be remapped, no other one is needed. It runs on the factory map."
                                       : parts_.original && parts_.Stock() ? parts_.carburettor ? "Stock jets and timing. The jets and the distributor each serve the whole range." : "A stock engine on its factory map. A little more is hidden in it."
                                       : dyno::StockFuelling(parts_) ? "As it left the factory: one mixture screw, one distributor. Big carburettors bring jets."
                                       : parts_.carburettor ? "The carburettors came with safe, rich jets. Main jet first, air jet for high revs, then the distributor."
                                       : "New parts run on the base map: safe and rich. The rest is up to you."
                               : "The stock ECU is locked. Buy an ECU in Electronics to tune.";
    if (!TiredParts().empty()) RemarkOnRefusal();
}

double DynoVisit::Worn() const { // the share of its power that wear has left, over the upper half of the revs
    const wear::Wear worn = wear::Of(config_);
    double sum = 0;
    for (int z = 2; z < dyno::kZones; z++) sum += wear::PowerLeft(worn, parts_, map_, parts_.ZoneRpm(z)) / (dyno::kZones - 2);
    return sum;
}

std::string DynoVisit::TiredParts(bool percent) const { // what the tuner refuses to work on; the oil is not his business
    const wear::Wear worn = wear::Of(config_);
    std::string list;
    const auto add = [&](const char* name, double wear) { if (100 * (1 - wear) < kTunerNeeds - 1e-6) list += (list.empty() ? "" : ", ") + std::string(name) + (!percent ? std::string() : wear >= 1 ? std::string(" dead") : Format(" %d%%", int((1 - wear) * 100 + 1e-6))); };
    add("engine", worn.engine);
    if (parts_.Turbo()) add("turbo", worn.turbo);
    add("clutch", worn.clutch);
    if (!parts_.diesel && worn.coils >= 1) add("ignition coil", 1);
    if (worn.injectors >= wear::kClogged) add(parts_.carburettor ? "jets" : "injectors", percent ? std::min(1.0, worn.injectors) : 1);
    return list;
}

namespace {
unsigned Dice() { static std::minstd_rand dice{std::random_device{}()}; return unsigned(dice()); }
} // namespace

void DynoVisit::Remark(const words::Say& list) { quote_ = words::Pick(list, Dice()), quoteFor_ = message_, next_.clear(); }

void DynoVisit::RemarkOnRefusal() {
    const std::string list = TiredParts();
    Remark(words::kTunerRefuses[list.find(',') != std::string::npos ? words::kNoSeveral : list == "engine" ? words::kNoEngine : list == "turbo" ? words::kNoTurbo : list == "clutch" ? words::kNoClutch
                                : list == "ignition coil" ? words::kNoCoil : list == "jets" ? words::kNoJets : words::kNoInjectors]);
}

void DynoVisit::RemarkOnCar() { // what he saw on it, the silliest first
    std::vector<const words::Say*> mods, odd;
    for (int m = 0; m < words::kTunerMods; m++) if (parts_.backyard >> m & 1) mods.push_back(&words::kTunerMod[m]);
    const wear::Wear worn = wear::Of(config_);
    const auto see = [&](bool is, int kind) { if (is) odd.push_back(&words::kTunerCar[kind]); };
    see(parts_.turboStage >= 2 && !parts_.clutchStage, words::kStockClutch), see(parts_.WeakSpark(), words::kWeakCoils), see(parts_.ShortOfFuel(), words::kNoFuel);
    see(parts_.turboStage >= 3 && !parts_.forged, words::kStockRods), see(std::max({worn.engine, parts_.Turbo() ? worn.turbo : 0, worn.clutch}) > .1, words::kTired);
    see(mods.size() >= 5, words::kFullBackyard);
    if (!mods.empty() && (odd.empty() || Dice() % 3)) return Remark(*mods[Dice() % mods.size()]);
    if (!odd.empty() && Dice() % 4) return Remark(*odd[Dice() % odd.size()]);
    if (Dice() % 3 == 0) {
        if (parts_.diesel) return Remark(words::kTunerCar[words::kDieselCar]);
        if (parts_.carburettor) return Remark(words::kTunerCar[words::kCarburettorCar]);
        if (parts_.Stock()) return Remark(words::kTunerCar[words::kStockCar]);
    }
    Remark(words::kTunerGood);
}

std::string DynoVisit::WornText() const { return "Worn parts: " + TiredParts() + ". The tuner needs 80%: go to the Workshop."; }

std::vector<DynoRun::Point> DynoVisit::Curve(const CarConfig& config, const dyno::Map* map, double heat, int* revLimit) const {
    CarConfig copy = config;
    sim::CarParams record{};
    uint8_t out[0x200]{};
    const dyno::Preview preview(map, heat);
    career::BuildMenuRecord(tables_, copy, record);
    const bool soft = record.reserved15E[13] == sim::kPhaseMark, cams = soft || record.reserved15E[13] == sim::kVtecMark; // the step is drawn at every 100 rpm, not at the samples of the curve
    record.reserved15E[13] = 0;
    career::CarPowerFigures(record, out);
    auto at = [&](int o) { return int(int16_t(out[o] | out[o + 1] << 8)); };
    std::vector<DynoRun::Point> points, curve;
    for (int i = 0; i < at(0x0A); i++) points.push_back({at(0x0C + i * 2), at(0x4C + i * 2) * .980665, 0});
    const int top = at(8);
    if (revLimit) *revLimit = top;
    for (int rpm = 1500; rpm <= top; rpm += 100) {
        double nm = TorqueAt(points, rpm);
        if (cams) nm *= sim::CamShare(rpm, record.reserved15E[12] * 50, rpm >= record.reserved15E[11] * 100, soft) / 4096.;
        curve.push_back({rpm, nm, nm * rpm / 7023.5});
    }
    return curve;
}

DynoRun DynoVisit::Measure(const dyno::Map& chosen) const {
    DynoRun r;
    const dyno::Map map = dyno::Raced(chosen, parts_);
    r.cold = Curve(config_, &map, 0), r.hot = Curve(config_, &map, 1);
    for (const auto& p : r.cold) {
        if (p.power > r.peakPower) r.peakPower = p.power, r.powerRpm = p.rpm;
        if (p.torqueNm > r.peakTorque) r.peakTorque = p.torqueNm, r.torqueRpm = p.rpm;
    }
    for (const auto& p : r.hot) r.hotPower = std::max(r.hotPower, p.power);
    for (size_t i = 0; i < r.zones.size(); i++) { // as in a race: a cold pull hides the knock
        r.zones[i] = dyno::Read(parts_, map, parts_.ZoneRpm(int(i)), dyno::RaceHeat(map));
        r.zones[i].knock = dyno::RaceKnock(parts_, map, int(i));
    }
    r.percent = Percent(chosen);
    if (vtec::Marked(config_) && !map.camOff && vtec::EngineOf(tables_.RowAs<EngineRow>(kTableEngine, config_.engine).carId).Turns()) {
        CarConfig still = config_;
        still.flags &= uint8_t(~vtec::kMark);
        r.fixedCam = Curve(still, &map, 0), r.camName = vtec::EngineOf(tables_.RowAs<EngineRow>(kTableEngine, config_.engine).carId).name;
    }
    return r;
}

DynoRun DynoVisit::FactoryRun() const {
    DynoRun r;
    r.cold = Curve(stock_ ? *stock_ : config_, nullptr, 0), r.hot = r.cold;
    for (const auto& p : r.cold) {
        if (p.power > r.peakPower) r.peakPower = p.power, r.powerRpm = p.rpm;
        if (p.torqueNm > r.peakTorque) r.peakTorque = p.torqueNm, r.torqueRpm = p.rpm;
    }
    r.hotPower = r.peakPower;
    return r;
}

double DynoVisit::Percent(const dyno::Map& map) const { // of the three maps: the antilag's heat and the smoke map are not counted
    const double gain = bestShare_ - stockShare_;
    dyno::Map maps = map;
    maps.antilag = maps.smoke = 0;
    return gain <= 0 ? 100 : std::clamp((MeanPower(Curve(fresh_, &maps, 1), parts_) - stockShare_) / gain * 100, 0.0, 100.0);
}

double DynoVisit::Potential() const {
    // The rules (the tuner's 80, Simple's 90) count from the factory map up to the best one. On a car as it left the factory
    // that is a horsepower or two, and "36 %" of it looks like a sick engine: there it says that it is the factory's.
    return AsBuilt() ? 100 : run_.percent;
}

bool DynoVisit::AsBuilt() const { // the maker's map on the maker's engine: nothing to compare it with
    return (!parts_.computer && !parts_.pump) || (parts_.Stock() && !dyno::Find(config_.pad82) && !Dirty());
}

std::string DynoVisit::PotentialText() const { return AsBuilt() ? std::string(parts_.Mechanical() ? "Factory setup" : "Factory map") : Format("Potential %.0f%%", Potential()); }

DynoLive DynoVisit::Live(double rpm) const {
    DynoLive l;
    if (rpm < 1500 || run_.cold.empty()) return l;
    const auto z = dyno::Read(parts_, pulled_, rpm, dyno::RaceHeat(pulled_));
    l.load = true, l.boost = z.boost * wear::TurboBoost(wear::Of(config_)) * std::clamp((rpm - 1300) / 1200, 0.0, 1.0), l.afr = z.afr, l.knock = z.knock;
    l.torqueNm = TorqueAt(run_.cold, int(rpm)), l.power = l.torqueNm * rpm / 7023.5;
    return l;
}

double DynoVisit::PullRpm(double reveal) const {
    if (reveal >= 1 || run_.cold.empty()) return 800;
    if (reveal < .12) return 800 + 700 * reveal / .12; // the car is brought up to speed first
    const double top = run_.cold.back().rpm;
    if (reveal < kLimiterFrom) return 1500 + (top - 1500) * (reveal - .12) / (kLimiterFrom - .12);
    // Held against the limiter: down while it cuts, up again.
    const double drop = pulled_.hardCut ? 150 : 500, fall = pulled_.hardCut ? .012 : .028, rise = pulled_.hardCut ? .008 : .022;
    const double at = std::fmod(reveal - kLimiterFrom, fall + rise);
    return top - drop * (at < fall ? at / fall : 1 - (at - fall) / rise);
}

bool DynoVisit::Cutting(double reveal) const {
    if (reveal < kLimiterFrom || reveal >= 1) return false;
    const double fall = pulled_.hardCut ? .012 : .028, rise = pulled_.hardCut ? .008 : .022;
    return std::fmod(reveal - kLimiterFrom, fall + rise) < fall;
}

void DynoVisit::Pull() {
    previous_ = run_, hasPrevious_ = !run_.cold.empty(), before_.clear();
    live_ = showDrive_ = false, seen_ = 0;
    HoldBack();
    run_ = Measure(map_), pulled_ = dyno::Raced(map_, parts_);
    (void)Curve(config_, &map_, 0, &revLimit_);
    FindTrouble();
    // The advice is about the player's own map: what a smoke map adds is meant to be there.
    const dyno::Map own = dyno::WithoutSmoke(pulled_);
    auto zones = run_.zones;
    if (map_.smoke) for (size_t i = 0; i < zones.size(); i++) zones[i] = dyno::Read(parts_, own, parts_.ZoneRpm(int(i)), dyno::RaceHeat(own));
    int knocking = 0, lean = 0, smoke = 0, hot = 0, injectors = 0, misfires = 0;
    for (const auto& z : zones) misfires += z.misfire > 1e-6, knocking += z.knock > dyno::kKnockShown, lean += z.afr > (parts_.diesel ? 99 : 13.4), smoke += parts_.diesel && z.afr < 16, hot += z.exhaustTemp > 950, injectors += z.injectorDuty > 1;
    message_ = !parts_.computer && !parts_.carburettor && parts_.Stock() ? "The factory map. To change it, fit an aftermarket ECU."
               : injectors && parts_.carburettor ? parts_.Turbo() && !parts_.fuel ? "No more fuel comes through. Fit a bigger fuel pump or a smaller main jet." : "No more fuel comes through. Fit a smaller main jet."
               : injectors && parts_.diesel ? parts_.fuel ? "Fuel pump and nozzles maxed out. Not enough fuel: lower the boost or fit bigger ones." : "Fuel pump and nozzles maxed out. Not enough fuel for this boost: fit bigger ones from Fuel."
               : injectors ? parts_.fuel ? "Injectors maxed out. Not enough fuel: lower the boost or fit bigger ones." : "Injectors maxed out. Not enough fuel: lower the boost or fit a bigger pump and injectors from Fuel."
               : knocking && parts_.turboStage && !parts_.original && !parts_.intercooler ? "Knock: the boost is hot. Fit an intercooler, or retard the ignition and lower the boost."
               : knocking && parts_.carburettor ? "Knock detected. Turn the distributor back or fit a bigger main jet."
               : knocking ? "Knock detected. Retard the ignition, add fuel or lower the boost."
               : parts_.clutchNm > 0 && run_.peakTorque > parts_.clutchNm
                          ? Format("The clutch slips above %.0f Nm. Fit a stronger one in the tune shop.", parts_.clutchNm)
               : map_.smoke ? Format("Too rich on purpose: the smoke map burns %.0f%% more fuel. Hot exhaust, faster wear.", dyno::kSmokeFuel[size_t(map_.smoke)] * 100)
               : smoke    ? "Black smoke: more fuel than air. Take some out or add boost."
               : lean && dyno::StockFuelling(parts_) ? "Too lean. Turn the mixture screw out."
               : lean && parts_.carburettor ? run_.zones[0].afr > 13.2 ? "Too lean. Fit a bigger main jet." : "Lean at high revs. Fit a smaller air jet."
               : lean     ? "Too lean. Add fuel where the AFR is above 13."
               : hot      ? "High exhaust temperature. Power will drop after a few laps."
               : misfires ? "Misfires: the stock coils are too weak above 1.2 bar. Fit stronger ones or lower the boost."
               : map_.sets && map_.mode == dyno::kAggressive ? "All the power, at a price: harm after 2 hard minutes, fast wear, 40% more fuel."
               : map_.hold ? "Clean, and as far as Simple goes: it stops at 90%. The rest is in Advanced."
               : run_.percent <= 98.5 && Potential() > 95 ? AsBuilt() ? parts_.Mechanical() ? "Clean pull. This is the setup it was built with." : "Clean pull. This is the map it was built with." : "Clean pull. This engine has very little left to find."
               : run_.percent > 98.5 ? "Perfect. There is nothing left in these parts."
               : springBest_ < 95 ? run_.percent > springBest_ - 1.5 ? "The best for this boost. More needs a Manual Boost Controller."
                                                                     : parts_.pump ? "The screws give a little, a Manual Boost Controller a lot." : "The jets give a little more, a Manual Boost Controller a lot."
                                     : "Clean pull. There is more to find.";
}

void DynoVisit::Move(int dx, int dy) {
    quote_.clear();
    if (screen_ == kList) { MoveList(dx, dy); return; }
    if (screen_ == kTable) { MoveCell(dx, dy, false); return; }
    if (screen_ == kChooser) { ChooseMode(dx); return; }
    const int before = row_;
    row_ = std::clamp(row_ + dy, 0, int(kRows) - 1);
    if (!parts_.computer && !parts_.pump) row_ = kButtons;
    if (row_ == kCams && !CamCells()) row_ = std::clamp(row_ + (dy < 0 ? -1 : 1), 0, int(kRows) - 1);
    if (row_ == kRevLimit && before != row_) column_ = 0;
    column_ = std::clamp(column_ + dx, 0, LastColumn());
}

int DynoVisit::LastColumn() const {
    if (row_ == kButtons) return int(kButtonCount) - 1;
    if (row_ == kRevLimit) return parts_.camMode ? 4 : 3;
    if (row_ == kCams) return std::max(CamCells(), 1) - 1;
    if (parts_.Mechanical() && (row_ == kBoost || row_ == kIgnition)) return 0;
    if (parts_.pump && row_ == kFuel) return 0;
    if (parts_.carburettor && row_ == kFuel) return dyno::StockFuelling(parts_) ? 0 : 1;
    return 4;
}

int DynoVisit::CamCells() const { return parts_.camMode == dyno::kCamAngle ? dyno::kZones : parts_.camMode == dyno::kCamLift ? 1 : parts_.camMode ? 2 : 0; }

void DynoVisit::ChangeCams(int by) {
    const char* const name = parts_.camName;
    if (map_.camOff) { message_ = Format("%s is off. Switch it on in the row below first.", name); return; }
    const auto span = dyno::CamSpanOf(parts_, map_);
    if (parts_.camMode == dyno::kCamAngle) {
        if (!map_.camSet) for (int z = 0; z < dyno::kZones; z++) map_.camAngle[size_t(z)] = dyno::FactoryCamAngle(parts_, z);
        map_.camSet = true, map_.camAngle[size_t(column_)] += by;
    } else if (parts_.camMode == dyno::kCamLift || (parts_.camMode == dyno::kCamSwitch && column_ == 1)) map_.vtec100 = dyno::Changeover(parts_, map_) / 100 + by;
    else if (column_ == 0) map_.camOn100 = std::min(span.on / 100 + by, span.off / 100 - dyno::kCamRoom100);
    else map_.camOff100 = std::max(span.off / 100 + by, span.on / 100 + dyno::kCamRoom100);
    dyno::Clamp(map_, parts_);
    const auto made = dyno::CamSpanOf(parts_, {}), now = dyno::CamSpanOf(parts_, map_);
    if (parts_.camMode == dyno::kCamAngle)
        message_ = Format("%s at %d rpm: %d° of advance (factory: %d°). Too much or too little loses torque. Pull to see it.", name, parts_.ZoneRpm(column_), map_.camAngle[size_t(column_)], dyno::FactoryCamAngle(parts_, column_));
    else if (parts_.camMode == dyno::kCamLift)
        message_ = Format("%s changes to the big cam at %d rpm (factory: %d). Too early loses torque, too late leaves a hole. Pull to see it.", name, dyno::Changeover(parts_, map_), parts_.vtecFactory);
    else if (column_ == 0) message_ = Format("%s turns the intake cam forward at %d rpm (factory: %d). Too early or too late loses torque.", name, now.on, made.on);
    else message_ = Format("%s turns the intake cam back at %d rpm (factory: %d). Too early or too late loses torque.", name, now.off, made.off);
}

bool DynoVisit::NeedsComputer() {
    if (parts_.computer || parts_.pump) return false;
    message_ = "Buy an ECU in Electronics first. The stock ECU can't be tuned.";
    return true;
}

void DynoVisit::Change(int by) {
    if (screen_ == kChooser || screen_ == kList) return;
    if (screen_ == kTable && OpenTable() >= 0) { ChangeCells(by); return; }
    if (row_ == kButtons || NeedsComputer()) return;
    const Tuning tuning(*this);
    const size_t i = size_t(column_);
    if (row_ == kBoost || row_ == kIgnition || row_ == kFuel || (parts_.diesel && row_ == kRevLimit && column_ == 3)) LeaveEco();
    if (row_ == kCams) { ChangeCams(by); return; }
    if (row_ == kLaunch || row_ == kGears) { ChangeStart(by); return; }
    if (row_ == kBoost) {
        if (!parts_.Turbo()) { message_ = "This car has no turbo."; return; }
        if (parts_.springOnly) { message_ = "The spring of the wastegate holds the boost. Fit a Manual Boost Controller from Electronics to set it."; return; }
        if (parts_.Mechanical()) { // one valve in the hose
            map_.boost10.fill(std::clamp(dyno::PeakBoost10(map_) + by, 0, dyno::BoostLimit10(parts_)));
            message_ = "The boost controller sets one pressure for the whole range. More boost needs more fuel.";
        } else map_.boost10[i] += by;
    } else if (parts_.pump && (row_ == kIgnition || row_ == kFuel)) { // the whole curve moves, its shape is the pump's own
        auto& all = row_ == kFuel ? map_.fuel : map_.ignition;
        const int least = row_ == kFuel ? -20 : 0, most = row_ == kFuel ? 80 : 40;
        const auto [low, high] = std::minmax_element(all.begin(), all.end());
        const int step = std::clamp(by, std::min(0, least - *low), std::max(0, most - *high));
        for (int& v : all) v += step;
        message_ = !step ? "That is the end of the thread." : row_ == kFuel ? "The fuel screw gives more over the whole range: more power, then smoke and heat."
                         : "The pump turns on its bolts and moves the whole curve: up is earlier.";
    } else if (parts_.carburettor && row_ == kIgnition) {
        map_.distributor += by;
        message_ = "The distributor moves the whole curve: up is earlier. Stop before it knocks.";
    } else if (parts_.carburettor && row_ == kFuel) {
        (i ? map_.airJet : map_.mainJet) += by;
        message_ = i ? "Air jet: bigger is leaner, mostly at high revs."
                   : dyno::StockFuelling(parts_) ? "The mixture screw works over the whole range: up is richer." : "Main jet: bigger is richer over the whole range.";
    } else if (row_ == kIgnition) map_.ignition[i] += by;
    else if (row_ == kFuel) map_.fuel[i] += by;
    else if (column_ == 0) map_.revLimit100 += by;
    else if (column_ == 1) map_.hardCut += parts_.pump ? 0 : by;
    else if (column_ == 2) {
        const int late = dyno::OverrunStep(dyno::Overrun(map_), by, parts_.diesel);
        map_.pops = dyno::PopsOf(late), map_.overrun = late;
    } else if (column_ == 4) map_.camOff = by < 0;
    else (parts_.diesel ? map_.smoke : map_.antilag) += by;
    if (parts_.carburettor) dyno::SetJets(map_, parts_);
    dyno::Clamp(map_, parts_);
    if (row_ != kRevLimit) return;
    if (parts_.pump && column_ == 1) { message_ = "A mechanical governor holds the revs. There is no ECU to cut the fuel hard."; return; }
    if (parts_.carburettor && column_ > 0) { message_ = column_ == 2 ? "No ECU, so no overrun to set. Carburettors pop by themselves when you lift, more with rich jets or a late distributor." : "No ECU on this engine: jets and a distributor only."; return; }
    (void)Curve(config_, &map_, 0, &revLimit_);
    if (column_ == 4) {
        message_ = !map_.camOff ? Format("%s on. Set it in the row above, or let the tuner do it.", parts_.camName)
                   : parts_.camMode == dyno::kCamLift ? Format("%s off: the engine stays on the small cam and runs out of breath at the top.", parts_.camName)
                                                      : Format("%s off: the cams stand still. Less torque at low and middle revs.", parts_.camName);
        return;
    }
    if (column_ == 0) message_ = LimiterText();
    static constexpr const char* kCut[] = {"Soft cut: the fuel stops and the revs drop 500 rpm. Quiet, like the factory.",
                                           "Hard cut: the ignition bounces off the limit. Fast and loud."};
    static constexpr const char* kAntilag[] = {"Antilag off.", "Light antilag: the turbo slows down less off the throttle. A little more heat.",
                                               "Rally antilag: boost is there at once. Weak engine braking, lots of heat: add fuel."};
    static constexpr const char* kPost[] = {"Post-injection off: no fuel when you lift. Quiet and clean.",
                                            "Post-injection 1: a drop of late fuel when you lift. A dull thump now and then.",
                                            "Post-injection 2: a few dull thumps and a puff of soot. A warmer exhaust.",
                                            "Post-injection 3: more thumps, more soot. Burns more fuel, a little more turbo wear.",
                                            "Post-injection 4: long, deep thuds when you lift and shift. Hot exhaust, more turbo wear.",
                                            "Post-injection 5: heavy thuds and clouds of soot. Very hot exhaust, the turbo wears fast."};
    static constexpr const char* kSmoke[] = {"Smoke map off: only the fuel of your own map.",
                                             "Light smoke map: a black cloud when you hit the throttle or shift, then a haze. A little more heat and wear.",
                                             "Strong smoke map: thick black smoke under throttle. No extra power, much hotter exhaust, turbo and engine wear fast."};
    if (column_ == 1) message_ = parts_.diesel && map_.hardCut ? "Hard cut: the injection chops on and off at the limit. Deep thuds and puffs of soot." : kCut[map_.hardCut];
    if (column_ == 2 && parts_.pump) message_ = "A mechanical injection pump can't add late fuel. Post-injection needs a diesel with electronic injection.";
    else if (column_ == 2 && parts_.diesel) message_ = kPost[dyno::PostLevel(dyno::Overrun(map_))];
    else if (column_ == 2) {
        const int late = dyno::Overrun(map_);
        message_ = !late ? "Overrun off: the fuel is cut when you lift. Quiet and cool."
                         : Format("Overrun: the spark comes %d° late when you lift. %s", late, late <= dyno::kLightOverrun ? "A short crackle." : late <= 20 ? "Pops and bangs, a warmer exhaust, a little more wear." : late <= dyno::kStrongOverrun ? "Long, loud bangs. Hot exhaust, more wear on turbo and engine." : "Big bangs and flames. Very hot exhaust, the turbo and the engine wear fast.");
    }
    if (column_ == 3 && parts_.diesel) message_ = kSmoke[map_.smoke];
    else if (column_ == 3) message_ = dyno::AntilagFits(parts_) ? kAntilag[map_.antilag] : parts_.antilagStage ? Format("Antilag needs Turbo Stage %d%s.", parts_.antilagStage, parts_.antilagStage == 3 ? " or 4" : "") : "Antilag needs a turbo.";
}

int DynoVisit::GearCells() const {
    CarConfig copy = config_;
    sim::CarParams record{};
    career::BuildMenuRecord(tables_, copy, record);
    return std::clamp<int>(record.gearCount, 1, 6);
}

void DynoVisit::ChangeStart(int by) {
    if (row_ == kGears) {
        int& cut = map_.gearCut[size_t(std::clamp(column_, 0, 5))];
        cut = std::clamp(cut - by * dyno::kGearStep, 0, dyno::kMostGearCut);
        message_ = !cut ? Format("Gear %d: all the boost of the map.", column_ + 1)
                        : Format("Gear %d: at most %.2f bar. Less wheelspin, but less pull too.", column_ + 1, dyno::PeakBoost10(map_) / 10. * (100 - cut) / 100);
        return;
    }
    (void)Curve(config_, &map_, 0, &revLimit_);
    if (column_ == 2) {
        map_.flatShift = by > 0;
        message_ = !map_.flatShift ? "Flat shift off: the throttle closes for every shift." : parts_.Turbo() ? "Flat shift on: the next gear starts with full boost. A little more turbo wear."
                                                                                                             : "Flat shift on: the revs drop faster and the shift is shorter.";
        return;
    }
    if (!map_.launch100) map_.launch100 = std::clamp(revLimit_ / 200, dyno::kLeastLaunch100, dyno::kMostLaunch100);
    if (column_ == 0) map_.launch = by > 0;
    else map_.launch100 = std::clamp(map_.launch100 + by, dyno::kLeastLaunch100, std::min(dyno::kMostLaunch100, revLimit_ / 100 - 5));
    message_ = !map_.launch ? "Launch control off." : Format("Launch control: full throttle on the grid holds %d rpm.", map_.launch100 * 100);
}

void DynoVisit::LoadBaseMap() {
    if (NeedsComputer()) return;
    const Tuning tuning(*this);
    based_ = true;
    LeaveEco();
    const bool modes = map_.modes;
    const auto sets = map_.sets;
    const int mode = map_.mode;
    const bool tables = Advanced();
    map_ = ServerMap(); // the starting point: the rev limit and the tuner's progress go too
    map_.parts = parts_.Key(), map_.modes = modes, map_.mode = mode;
    map_.sets = sets;
    if (tables) dyno::SetTables(map_, parts_, dyno::TablesOf(parts_, map_));
    Pull();
    message_ = parts_.pump ? "Every screw is back at a safe setting. " + message_ : parts_.carburettor ? "Back to the safe jets and timing. " + message_ : Dirty() ? "Base map for the parts on the car: safe, but weak. Flash the ECU to drive on it." : "This base map is in the ECU already.";
}

dyno::Map DynoVisit::ServerMap() const {
    if (parts_.carburettor || !dyno::ModesFit(parts_)) {
        dyno::Map m = dyno::BaseMap(parts_, map_.seed);
        dyno::TakeOutKnock(m, parts_, true);
        if (parts_.pump && dyno::Warnings(parts_, m) > 1e-6) { // the spring holds more boost than the pump's curve was drawn for
            const dyno::Map base = m;
            double least = 1e9;
            for (int fuel = -20; fuel <= 20; fuel += 2)
                for (int turn = -6; turn <= 8; turn++) {
                    dyno::Map tried = base;
                    for (size_t z = 0; z < size_t(dyno::kZones); z++) tried.fuel[z] += fuel, tried.ignition[z] += turn;
                    dyno::Clamp(tried, parts_);
                    const double score = dyno::Warnings(parts_, tried) * 1000 + std::abs(fuel) + std::abs(turn);
                    if (score < least) least = score, m = tried;
                }
        }
        return m;
    }
    constexpr double kWeak = 40; // % of the potential
    const dyno::Map safe = dyno::SafeMap(parts_, map_.seed, 0);
    dyno::Map best = safe;
    double low = 0, high = 1;
    for (int i = 0; i < 7; i++) {
        const double u = (low + high) / 2;
        const dyno::Map m = dyno::SafeMap(parts_, map_.seed, 0, {u, u, u, u, u}, &safe);
        const bool green = dyno::Warnings(parts_, m) <= dyno::Warnings(parts_, safe) + 1e-6; // a late spark heats the exhaust
        if (green) best = m;
        (green && Percent(m) > kWeak ? low : high) = u;
    }
    return best;
}

std::vector<std::string> DynoVisit::PartsList() const {
    std::vector<std::string> out;
    if (parts_.turboStage) out.push_back(Format("Turbo kit, Stage %d", parts_.turboStage));
    else if (parts_.factoryTurbo) out.push_back("Factory turbo");
    if (parts_.turboStage && !parts_.original && parts_.intercooler) out.push_back("Intercooler");
    if (parts_.fuel) out.push_back("Fuel pump, injectors");
    if (parts_.exhaust) out.push_back("Exhaust");
    if (parts_.cams) out.push_back(parts_.diesel ? "Engine tune" : "Sharp cams");
    if (parts_.ports) out.push_back("Ported head");
    if (parts_.forged) out.push_back("Forged internals");
    if (out.empty()) out.push_back("Stock engine");
    return out;
}

// $199 to $499: the class of the car, as for its parts, and $100 for a turbo.
int DynoVisit::TunerPrice() const { return prices::Tuner(uint32_t(std::max(0, career::ClassPrice(tables_, carId_))), parts_.Turbo()); }

// He stops at a safe 80 % of the potential: the rest is the player's to find.
constexpr int kTunersBest = 80;

// And Simple at 90: the last tenth is for the full tables.
constexpr double kSimplesBest = 90;

void DynoVisit::HoldBack() {
    if (!map_.sets || map_.mode != dyno::kNormal) return;
    dyno::Map m = map_;
    m.antilag = m.smoke = m.hold = map_.hold = 0;
    const double gain = bestShare_ - stockShare_, most = stockShare_ + kSimplesBest / 100 * gain;
    if (gain <= 0) return;
    if (const double mean = MeanPower(Curve(fresh_, &m, 1), parts_); mean > most) map_.hold = std::clamp(int(std::ceil(1000 * (1 - most / mean) - 1e-6)), 0, 500);
    for (int k = 0; k < 5 && map_.hold && Percent(map_) > kSimplesBest; k++) map_.hold++; // the curve is in whole numbers
}

void DynoVisit::Stow() {
    if (!map_.sets) return;
    const bool measured = dyno::Raced(map_, parts_) == pulled_;
    HoldBack();
    map_ = dyno::Stowed(map_, parts_, int(std::lround(Percent(map_))));
    if (measured) pulled_ = dyno::Raced(map_, parts_); // put away, not changed: no "pull again"
}

void DynoVisit::LeaveEco() {
    if (!map_.sets || (map_.mode != dyno::kEco && map_.mode != dyno::kAggressive)) return;
    Stow(), map_ = dyno::SetMode(map_, dyno::kNormal), Pull();
    message_ = "This is Normal now. Eco and Aggressive follow it by themselves.";
}

void DynoVisit::TablesFromSimple() {
    Stow();
    dyno::Map m = dyno::SetMode(map_, dyno::kNormal);
    m.mode = dyno::kAdvanced, m.hold = m.smoke = 0;
    dyno::SetTables(m, parts_, dyno::TablesOf(parts_, m));
    map_ = m, untouched_ = m.tables;
}

// Its zones are Normal, its tables Advanced. Zones that go further than Simple does now are kept whole, as the Advanced map.
void DynoVisit::ThreeMaps(bool saved) {
    dyno::Map was = map_, simple = map_, full = map_;
    std::optional<dyno::Map> other;
    if (const auto kept = map_.other ? dyno::Find(uint16_t(map_.other)) : std::nullopt; kept && dyno::SameParts(kept->parts, parts_)) other = dyno::CurrentMap(uint16_t(map_.other), parts_);
    bool advanced = bool(was.tables);
    if (advanced) { if (other && !other->tables) simple = *other; }
    else if (other && other->tables) full = *other, advanced = true;
    else if (saved && bestShare_ > stockShare_ && Percent(was) > kSimplesBest + .5) advanced = true, full.smoke = 0, dyno::SetTables(full, parts_, dyno::TablesOf(parts_, full));
    const bool runs = was.tables || (advanced && !(other && other->tables)); // it drives on what is Advanced now
    const int mode = was.modes && was.mode != dyno::kAdvanced ? was.mode : runs ? int(dyno::kAdvanced) : int(dyno::kNormal);
    map_ = dyno::Together(was, parts_, simple, advanced ? &full : nullptr, mode);
    for (const int k : {int(dyno::kAdvanced), int(dyno::kNormal)}) if (k != dyno::kAdvanced || advanced) map_ = dyno::SetMode(map_, k), Stow();
    map_ = dyno::SetMode(map_, mode);
}

bool DynoVisit::TunerReady() {
    if (!BaseFirst()) return true;
    baseAsked_ = true;
    message_ = parts_.Mechanical() ? "Tuner: load the safe setup first, I start from it." : "Tuner: load a base map first, I start from it.";
    return false;
}

bool DynoVisit::MayLeave() {
    if (!tuned_ || !Dirty()) return true;
    if (screen_ == kTable) CloseMap();
    if (screen_ == kChooser) advancedChosen_ = Advanced(), EnterMode();
    if (screen_ == kList) listButtons_ = true;
    else row_ = kButtons;
    column_ = kSave;
    message_ = parts_.Mechanical() ? "Save the setup before you leave." : "Always flash your ECU before leaving. An unfinished map may brick it.";
    return false;
}

bool DynoVisit::HireTuner(int money) {
    if (Advanced()) return false; // the full tables are the player's own work, see AutoAfr
    const Tuning tuning(*this);
    const dyno::Map before = map_;
    LeaveEco();
    const dyno::Map normal = map_;
    const bool better = TuneFor(money);
    if (!better && map_ == normal && !(map_ == before)) {
        const std::string said = message_, quote = Quote();
        map_ = before, Pull(), message_ = said, quote_ = quote, quoteFor_ = said; // next_ stays
    }
    Stow();
    return better;
}

std::string DynoVisit::HeldBy(const dyno::Map& safe) const {
    const auto held = [&](auto&& zone) { for (int i = 0; i < dyno::kZones; i++) if (zone(dyno::Read(parts_, safe, parts_.ZoneRpm(i), 1))) return true; return false; };
    if (parts_.WeakSpark() && held([](const auto& z) { return z.boost > dyno::kSparkBoost10 / 10. - .05; })) return "The stock coils hold it back: fit stronger ones.";
    if (parts_.ShortOfFuel() && held([](const auto& z) { return z.injectorDuty > .9; })) return "The stock fuel pump holds it back: see Fuel.";
    if (springBest_ < 95 && Percent(safe) < kTunersBest - 2) return "The spring holds it back: fit a Boost Controller.";
    return {};
}

void DynoVisit::TellNext(const std::string& held) {
    constexpr double kWorthIt = 3; // points of the potential; less is not worth his price
    DynoVisit next = *this;
    next.random_ = [dice = std::minstd_rand{7}]() mutable { return std::uniform_real_distribution<double>(0, 1)(dice); };
    const double now = Percent(map_);
    const bool more = next.TuneFor(std::numeric_limits<int>::max(), true);
    const double most = more ? std::min<double>(kTunersBest, next.Percent(next.map_)) : now, power = run_.hotPower * (most - now) / 100 * (bestShare_ - stockShare_) / bestShare_;
    if (more && most >= now + kWorthIt && power < 1) {
        message_ += " Another session would find less than 1 HP.";
        next_ = "There is less than 1 HP left. Keep your money.";
    } else if (more && most >= now + kWorthIt) {
        message_ += Format(" Another session is needed: up to %.0f%%.", most);
        next_ = Format("Not done yet. One more session: up to %.0f%%.", most);
    } else {
        message_ += held.empty() ? " That's his limit." : " " + held;
        next_ = held.empty() ? "That's my limit. No need to book me again." : held;
    }
}

bool DynoVisit::TuneFor(int money, bool trial) {
    if (NeedsComputer()) return false;
    const int price = TunerPrice(), last = dyno::SameParts(map_.tunerParts, parts_) ? map_.tunerPercent : 0;
    if (!TiredParts().empty()) {
        message_ = "Tuner: " + TiredParts() + " too worn. I need 80%: go to the Workshop first.";
        RemarkOnRefusal();
        return false;
    }
    if (money < price) { message_ = "You don't have enough money."; Remark(words::kTunerBroke); return false; }
    const double now = Percent(map_);
    // His work is always safe: every reading green, on a hot engine too. What it costs is power, so his best can be below that.
    dyno::Map safe = dyno::SafeMap(parts_, map_.seed, map_.antilag);
    if (parts_.camMode == dyno::kCamAngle || parts_.camMode == dyno::kCamWindow || parts_.camMode == dyno::kCamSwitch) { // the same for a cam that turns
        const auto nearer = [](int own, int ideal, int his) { return std::abs(own - ideal) <= std::abs(his - ideal) ? own : his; };
        const auto miss = [&](int most) { return int(std::lround((random_() - .5) * 2 * most)); };
        if (parts_.camMode == dyno::kCamAngle) {
            safe.camSet = true;
            for (int z = 0; z < dyno::kZones; z++) {
                const int ideal = dyno::IdealCamAngle(parts_, map_.seed, z);
                safe.camAngle[size_t(z)] = nearer(dyno::CamAngle(parts_, map_, z), ideal, ideal + miss(2));
            }
        } else {
            const auto ideal = dyno::IdealCamSpan(parts_, map_.seed), own = dyno::CamSpanOf(parts_, map_);
            safe.camOn100 = nearer(own.on, ideal.on, ideal.on + 100 * miss(2)) / 100;
            if (parts_.camMode == dyno::kCamWindow) safe.camOff100 = nearer(own.off, ideal.off, ideal.off + 100 * miss(2)) / 100;
        }
        dyno::Clamp(safe, parts_);
    }
    if (parts_.vtecFactory) { // close to the ideal, unless the player has found it already
        const int ideal = dyno::IdealChangeover(parts_, map_.seed), own = dyno::Changeover(parts_, map_), his = ideal + int(std::lround((random_() - .5) * 4)) * 100;
        safe.vtec100 = (std::abs(own - ideal) <= std::abs(his - ideal) ? own : his) / 100;
        dyno::Clamp(safe, parts_);
    }
    const auto eased = [&](const std::array<double, dyno::kZones>& ease) {
        dyno::Map m = dyno::SafeMap(parts_, map_.seed, map_.antilag, ease, &safe);
        return dyno::CopyCams(m, safe), m;
    };
    const double reach = std::min<double>(kTunersBest, Percent(safe)), allowed = std::max(dyno::Warnings(parts_, safe), parts_.pump ? dyno::Warnings(parts_, ServerMap()) : 0) + 1e-9;
    const bool green = dyno::Warnings(parts_, map_) <= allowed;
    int target = last && green ? int(std::lround(last + std::max(1.0, (reach - last) * (.35 + .65 * random_())))) : int(std::lround(reach * (70 + random_() * 26) / 95));
    if (green && now >= target && now < reach - 1.5) target = int(std::lround(now + std::max(1.0, (reach - now) * (.35 + .65 * random_())))); // a good start is no reason to send the car away
    target = std::min(target, std::max(1, int(std::lround(reach))));
    if (trial) target = std::max(1, int(std::lround(reach)));
    if (green && now >= std::min<double>(target, reach - .5)) {
        const std::string held = HeldBy(safe);
        message_ = last && !held.empty() ? "Tuner: that's my best. " + held
                 : !last && !held.empty() && springBest_ < 95 ? "Tuner: your map beats mine. " + held
                 : last ? Format("Tuner: that's my best and it is safe. The last %.0f%% is yours to find.", std::max(1.0, 100 - Potential())) : "Tuner: your map beats mine. Nothing changed, no charge.";
        Remark(last ? words::kTunerBest : words::kTunerBeaten);
        return false;
    }
    // A map with warnings that he cannot better, or his own of an earlier version (or with antilag added since): he makes it safe for nothing.
    bool amends = !green && (last || now >= reach - 1);
    if (amends) target = std::max(1, int(std::lround(std::min(now, reach))));
    dyno::Map found = map_;
    double miss = 1e9;
    const auto peak = [&](const dyno::Map& map) { // hot, as Percent sees it
        dyno::Map maps = map;
        maps.antilag = maps.smoke = 0;
        double most = 0;
        for (const auto& p : Curve(fresh_, &maps, 1)) most = std::max(most, p.power);
        return most;
    };
    const double top = green ? peak(map_) : 0; // a map with warnings has power it must give back
    double ceiling = 1e9; // nor does he put all of it at the top: the next session has to add there too
    double keeps = (safe.jets || parts_.pump) && now < 70 ? .97 : .996; // of the power at the top
    double deepest = .02;
    // Zones eased one by one leave holes: a zone far behind both of its neighbours, against his best map.
    const auto hole = [&](const dyno::Map& map) {
        if (safe.jets || parts_.pump) return 0.0; // one setting for all the zones
        std::array<double, dyno::kZones> share{};
        for (int z = 0; z < dyno::kZones; z++) share[size_t(z)] = dyno::Read(parts_, map, parts_.ZoneRpm(z), 1).multiplier / std::max(.01, dyno::Read(parts_, safe, parts_.ZoneRpm(z), 1).multiplier);
        double worst = 1 - share[0] / std::max(.01, share[1]) - .03; // a little less at the bottom is no hole
        for (size_t z = 1; z + 1 < share.size(); z++) worst = std::max(worst, 1 - share[z] / std::max(.01, std::min(share[z - 1], share[z + 1])));
        return worst;
    };
    constexpr double kOver = 200; // of `miss`: any map under his best is a better one
    const auto consider = [&](const dyno::Map& tried, double jitter) {
        if (dyno::Warnings(parts_, tried) > allowed) return;
        const double percent = Percent(tried);
        // Never over his best, however far the next step under it is. Only a map that is over it already and not safe is made safe where it is,
        // when nothing under his best will do (a rally car whose own map has nearly all there is): it gets no better than it was.
        const bool over = percent > kTunersBest + .4;
        if (over ? !amends || percent > now : !amends && percent <= now + .8) return;
        const double off = over ? kOver + percent : std::abs(percent - target) + jitter;
        if (off >= miss || hole(tried) > deepest) return;
        if (const double hp = peak(tried); hp > ceiling || (green && hp < top * keeps)) return; // paid work never costs horsepower at the top, whatever it adds elsewhere
        miss = off, found = tried;
    };
    if (safe.jets) {
        // Whole steps of two or three settings: between two of them can be more than the share he leaves to the player. So he tries
        // every step around his best, most of them on its safe side (richer, later); what knocks or runs lean he throws away.
        const bool screw = dyno::StockFuelling(parts_);
        for (int main = screw ? -4 : -2; main <= (screw ? 10 : 6); main++)
            for (int air = screw ? 0 : -1; air <= (screw ? 0 : 6); air++)
                for (int late = -4; late <= (screw ? 14 : 8); late++) {
                    dyno::Map tried = safe;
                    tried.mainJet += main, tried.airJet -= air, tried.distributor -= late;
                    dyno::SetJets(tried, parts_);
                    consider(tried, random_() * .6);
                }
    } else if (parts_.pump) { // his two or three screws, from the safe setup on
        const dyno::Map base = ServerMap();
        const int from = dyno::PeakBoost10(base), to = parts_.springOnly ? from : std::max(from, dyno::PeakBoost10(safe));
        for (int boost = from; boost <= to; boost += std::max(1, (to - from + 2) / 3))
            for (int fuel = -8; fuel <= 24; fuel += 2)
                for (int turn = -3; turn <= 7; turn++) {
                    dyno::Map tried = base;
                    if (parts_.Turbo() && !parts_.springOnly) tried.boost10.fill(boost);
                    for (size_t z = 0; z < size_t(dyno::kZones); z++) tried.fuel[z] += fuel, tried.ignition[z] += turn;
                    dyno::Clamp(tried, parts_);
                    consider(tried, random_() * .6);
                }
    } else {
        const auto search = [&](auto&& random) {
            double low = 0, high = 1; // how far from his best
            for (int i = 0; i < 8; i++) {
                const double u = (low + high) / 2;
                (Percent(eased({u, u, u, u, u})) > target ? low : high) = u;
            }
            ceiling = std::max(peak(eased({low, low, low, low, low})) * 1.01, green ? top * 1.002 : 0);
            for (int i = 0; i < 120 && miss > .6; i++) {
                std::array<double, dyno::kZones> ease{};
                for (double& u : ease) u = std::clamp(low + (random() - .5) * (i < 20 ? .2 : std::min(1.2, .2 + .02 * (i - 20))), 0.0, 1.0); // further apart when nothing near does
                consider(eased(ease), 0);
            }
        };
        if (!trial) search(random_);
        if (miss > .6 && !amends) { // straight to his best, always the same way: what TellNext has promised is what he finds
            target = std::max(1, int(std::lround(reach))), miss = 1e9, found = map_;
            std::minstd_rand dice{7};
            for (int i = 0; i < 2 && miss > .6; i++) search([&] { return std::uniform_real_distribution<double>(0, 1)(dice); });
        }
        // Hardly a map lies between this one and his best without a loss somewhere: any mix of the zones will do then, and at last one that
        // moves some of the power from the top down to where it is missing.
        ceiling = 1e9;
        std::minstd_rand dice{11};
        const auto mix = [&](auto&& from) { // each zone out of one of the maps
            dyno::Map mixed = safe;
            for (size_t z = 0; z < size_t(dyno::kZones); z++) {
                const dyno::Map& m = from(z);
                mixed.boost10[z] = m.boost10[z], mixed.ignition[z] = m.ignition[z], mixed.fuel[z] = m.fuel[z];
            }
            consider(mixed, 0);
        };
        std::vector<dyno::Map> steps; // from his best to the most careful one
        for (int round = 0; round < 4 && miss > kOver; round++) {
            if ((round && green && now > kTunersBest - 5) || (round == 3 && (green || amends))) break;
            if (round == 0) for (int k = 0; k <= 12; k++) { const double u = k / 12.; steps.push_back(eased({u, u, u, u, u})); }
            if (round == 1) deepest = .05;
            if (round == 2) keeps = .97;
            if (round == 3) amends = true, target = std::max(1, int(std::lround(std::min(now, reach)))); // no better one: then a safe one, for nothing
            consider(safe, 0);
            for (const size_t k : {0, 3, 6}) // his zones in some places, the ones it has in the others
                for (unsigned his = 1; his + 1 < 1u << dyno::kZones && miss > .6; his++) mix([&](size_t z) -> const dyno::Map& { return his >> z & 1 ? steps[k] : map_; });
            for (int i = 0; i < 300 && miss > .6; i++) mix([&](size_t) -> const dyno::Map& { return steps[std::uniform_int_distribution<size_t>(0, steps.size() - 1)(dice)]; });
        }
    }
    if (miss > 1e8) {
        const std::string held = HeldBy(safe);
        message_ = !held.empty() ? "Tuner: that's my best. " + held : now > kTunersBest - 5 ? Format("Tuner: that's my best and it is safe. The last %.0f%% is yours to find.", std::max(1.0, 100 - Potential())) : Percent(safe) > kTunersBest ? "Tuner: the next step up is past my 80%. That one is yours. No charge." : "Tuner: nothing left to improve here. No charge.";
        Remark(words::kTunerBest);
        return false;
    }
    found.revLimit100 = map_.revLimit100, found.parts = parts_.Key();
    found.hardCut = map_.hardCut, found.pops = map_.pops, found.overrun = map_.overrun, found.antilag = map_.antilag, found.smoke = map_.smoke;
    found.launch = map_.launch, found.launch100 = map_.launch100, found.flatShift = map_.flatShift, found.gearCut = map_.gearCut;
    found.sets = map_.sets;
    found.modes = map_.modes, found.mode = map_.mode;
    map_ = found;
    Pull();
    map_.tunerPercent = std::clamp(int(std::lround(run_.percent)), amends ? 1 : std::min(last, kTunersBest), kTunersBest), map_.tunerParts = parts_.Key();
    pulled_ = dyno::Raced(map_, parts_);
    if (trial) return true;
    const std::string held = HeldBy(safe);
    const auto advice = [&] { // the message has his next session in it already; what nobody else says is why the revs hang on the road
        return parts_.clutchNm > 0 && run_.peakTorque > parts_.clutchNm ? std::string("The clutch slips. Fit a stronger one.") : next_;
    };
    if (amends) {
        message_ = Format("Tuner: safe now, at %d%%. No charge.", int(std::lround(run_.percent)));
        TellNext(held);
        const std::string next = advice();
        Remark(words::kTunerAmends), next_ = next;
        return false;
    }
    message_ = Format("The tuner reached %d%% of the potential for $%s.", map_.tunerPercent, Thousands(price).c_str());
    TellNext(held);
    const std::string next = advice();
    RemarkOnCar(), next_ = next;
    return true;
}

bool DynoVisit::Saved() const { return dyno::Find(config_.pad82).has_value(); }

void DynoVisit::MeasureMaps() {
    mapPower_ = {};
    if (!map_.sets) return;
    const dyno::Map all = dyno::Stowed(map_, parts_, int(std::lround(run_.percent)));
    for (int k = 0; k < dyno::kModes; k++) if (dyno::HasMode(all, k)) mapPower_[size_t(k)] = Measure(dyno::SetMode(all, k)).peakPower;
}

std::array<DynoVisit::MapCard, 4> DynoVisit::MapCards() const {
    std::array<MapCard, 4> out{{{dyno::kEco, "Eco", "Saves fuel, has less power"}, {dyno::kNormal, "Normal", "The one you tune. Safe for a whole race"},
                                {dyno::kAggressive, "Aggressive", "All of the power, harm after 2 hard minutes"}, {dyno::kAdvanced, "Advanced", "Yours alone, with nothing held back"}}};
    const bool flashed = Flashed();
    for (auto& card : out) {
        const bool made = map_.sets && dyno::HasMode(map_, card.mode), own = card.mode == dyno::kAdvanced;
        card.ready = flashed && dyno::HasMode(stored_, card.mode) && (!own || stored_.sets->at[dyno::kAdvanced].tables);
        card.on = card.ready && stored_.mode == card.mode;
        card.power = made ? mapPower_[size_t(card.mode)] : 0;
        card.state = card.on ? "ACTIVE, THE CAR IS ON IT NOW" : card.ready ? "ACTIVE" : own && !(made && map_.sets->at[dyno::kAdvanced].tables) ? "NOT ACTIVE: tune it here and flash the ECU" : "NOT ACTIVE: press Flash ECU";
    }
    return out;
}

void DynoVisit::NextMode() {
    if (NeedsComputer()) return;
    if (!dyno::ModesFit(parts_) || !map_.sets) { message_ = parts_.pump ? "The screws hold one setup: Normal." : parts_.carburettor ? "Jets and a distributor hold one map: Normal." : "The four maps need an aftermarket ECU."; return; }
    if (Advanced()) { message_ = "Advanced is your own map, up to 100%. The others are on the Simple page."; return; }
    Stow();
    map_ = dyno::SetMode(map_, map_.mode == dyno::kNormal ? int(dyno::kEco) : map_.mode == dyno::kEco ? int(dyno::kAggressive) : int(dyno::kNormal));
    Pull();
    message_ = std::string(map_.mode == dyno::kNormal ? "Normal: this page's map, safe for a whole race." : map_.mode == dyno::kEco ? "Eco: made from Normal by itself. Less power, less fuel." : "Aggressive: 100%, but hot. Wears the engine fast, burns a lot.") + (Dirty() ? " Flash the ECU to start on it." : "");
}

std::string DynoVisit::LimiterText() const {
    int limit = 0;
    const auto curve = Curve(config_, &map_, 0, &limit);
    double peak = 0;
    int at = 0;
    for (const auto& p : curve) if (p.rpm <= limit && p.power > peak) peak = p.power, at = p.rpm;
    if (peak <= 0) return {};
    const auto power = [&](double rpm) { return TorqueAt(curve, int(rpm)) * rpm / 7023.5; };
    constexpr double kGearStep = 1.35; // a usual gap between two gears: what the next one would give here
    const double end = power(limit);
    int shift = limit;
    while (shift > at && power(shift) < .97 * power(shift / kGearStep)) shift -= 100;
    const std::string advice = at >= limit - 100 ? "The power still climbs here." : shift == limit ? "Worth revving this far." : Format("Shift at about %d: the next gear pulls harder.", (shift + 50) / 100 * 100);
    return Format("At %d rpm: %.0f %s, %.0f%% of the peak (at %d). %s", limit, gt2::PowerShown(end), gt2::PowerWordUp(), 100 * end / peak, at, advice.c_str());
}

std::vector<uint8_t> DynoVisit::FlashBytes() const {
    std::vector<uint8_t> out;
    for (size_t i = 0; i < dyno::kZones; i++) for (const int v : {map_.boost10[i], map_.ignition[i], map_.fuel[i]}) out.push_back(uint8_t(v));
    out.push_back(uint8_t(revLimit_ >> 8)), out.push_back(uint8_t(revLimit_));
    uint32_t n = 2166136261u;
    for (const uint8_t b : out) n = (n ^ b) * 16777619u;
    if (map_.tables) for (const auto& cells : map_.tables->cells) for (const int v : cells) if (out.size() < 512) out.push_back(uint8_t(v));
    while (out.size() < 512) n = (n ^ n >> 15) * 2246822519u + 1, out.push_back(uint8_t(n >> 24)); // the rest of the block
    return out;
}

std::string DynoVisit::FlashFile() const {
    std::string file;
    for (const char ch : name_) {
        const bool plain = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
        if (plain) file += ch >= 'a' ? char(ch - 32) : ch;
        else if (!file.empty() && file.back() != '_') file += '_';
        if (file.size() >= 18) break;
    }
    while (!file.empty() && file.back() == '_') file.pop_back();
    return (file.empty() ? std::string("MAP") : file) + ".BIN";
}

uint16_t DynoVisit::Store() {
    if (NeedsComputer()) return 0;
    Stow();
    const uint16_t id = dyno::Save(map_);
    tuned_ = false; // without room too: nobody is locked in over it
    if (!id) message_ = "No room for more maps.";
    else if (drivenLog_ && id != config_.pad82) dyno::datalog::Keep(id, *drivenLog_); // what the changes were made for
    if (id) config_.pad82 = fresh_.pad82 = id, stored_ = map_, message_ = parts_.Mechanical() ? "Setup saved to the car." : !map_.sets ? "The new map is in the ECU." : dyno::HasMode(map_, dyno::kAdvanced) && map_.sets->at[dyno::kAdvanced].tables ? "In the ECU. In a race: D-pad to MAP, up or down changes it. All four are ready." : "In the ECU. In a race: D-pad to MAP, up or down: Eco, Normal, Aggressive.";
    return id;
}

} // namespace gt2game
