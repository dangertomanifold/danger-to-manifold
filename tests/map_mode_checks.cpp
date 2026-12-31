// The three maps of a car (dyno::Mode): their power, heat, consumption and wear, the store, and what the D-pad does with them.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "../tools/gt2game/trim_board.h"
#include "gt2formats/car_params.h"
#include "gt2formats/engine_heat.h"
#include "gt2formats/exhaust_smoke.h"
#include "gt2formats/pit_work.h"
using namespace gt2;
using namespace gt2game;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

struct Seen { double power = 0, afr = 0, egt = 0, knock = 0, use = 0; };
static Seen Look(const dyno::Parts& p, const dyno::Map& m) {
    Seen s;
    for (int z = 1; z < dyno::kZones; z++) {
        const auto r = dyno::Read(p, m, p.ZoneRpm(z), dyno::RaceHeat(m));
        s.power += r.multiplier * p.ZoneRpm(z), s.use += r.multiplier * p.ZoneRpm(z) / r.afr;
        s.afr = std::max(s.afr, r.afr), s.egt = std::max(s.egt, r.exhaustTemp), s.knock = std::max(s.knock, dyno::RaceKnock(p, m, z));
    }
    return s;
}
// Minutes until the warning and the first harm, laps of 8 s on the throttle and 4 s off it; -1 = never in an hour.
struct Hot { double warned = -1, harmed = -1, most = 0; EngineHeat heat; };
static Hot Race(const dyno::Parts& p, const dyno::Map& m, double minutes = 60, EngineHeat from = {}, bool flat = false) {
    Hot h{-1, -1, 0, from};
    for (int s = 0; s < minutes * 1800; s++) {
        const bool on = flat || s % 360 < 240;
        const auto at = dyno::Read(p, m, p.ZoneRpm(3), dyno::RaceHeat(m));
        h.heat.Step(1 / 30., {on ? 1. : 0., on ? .85 : .6, on ? 170. : 110., on ? at.boost : 0, on ? at.afr : 14.7, on && at.knock > dyno::kKnockShown, at.exhaustTemp}, &p, &m);
        if (h.warned < 0 && h.heat.Danger()) h.warned = s / 1800.;
        if (h.harmed < 0 && h.heat.harm > 0) h.harmed = s / 1800.;
        h.most = std::max(h.most, h.heat.coolant);
    }
    return h;
}

int main() { try {
    dyno::SetStore({});
    struct Car { const char* name; dyno::Parts parts; };
    std::vector<Car> cars;
    dyno::Parts na; na.computer = na.exhaust = na.cams = na.ports = true;
    cars.push_back({"na", na});
    dyno::Parts small; small.computer = small.exhaust = true, small.turboStage = 1, small.boostCap10 = 6, small.intercooler = 1; cars.push_back({"stage 1", small});
    dyno::Parts big; big.computer = big.exhaust = big.ports = big.forged = true, big.turboStage = 4, big.boostCap10 = 18, big.intercooler = 1, big.fuel = 2, big.plugs = 2; cars.push_back({"stage 4", big});
    dyno::Parts sold; sold.computer = sold.original = sold.factoryTurbo = true, sold.boostCap10 = 9, sold.intercooler = 3; cars.push_back({"factory turbo", sold});
    dyno::Parts diesel; diesel.computer = diesel.diesel = diesel.factoryTurbo = true, diesel.turboStage = 1, diesel.boostCap10 = 14, diesel.intercooler = 1, diesel.fuel = 1; cars.push_back({"diesel", diesel});
    for (const auto& [name, p] : cars) {
        dyno::Map full = dyno::SafeMap(p, 77, 0);
        full.modes = true, full.parts = p.Key();
        const dyno::Map normal = dyno::WithMode(full, p, dyno::kNormal), eco = dyno::WithMode(full, p, dyno::kEco);
        const Seen a = Look(p, full), n = Look(p, normal), e = Look(p, eco);
        for (const auto& [mode, map, s] : {std::tuple{"aggressive", full, a}, {"normal", normal, n}, {"eco", eco, e}}) {
            const Hot h = Race(p, map), flat = Race(p, map, 60, {}, true);
            std::printf("%-14s %-10s power %.0f%% use %.0f%% boost %d ign %d fuel %+d afr %.1f egt %.0f knock %.1f | warned %.1f harmed %.1f most %.0f, flat out %.1f\n", name, mode, s.power / a.power * 100, s.use / a.use * 100,
                        dyno::PeakBoost10(map), map.ignition[2], map.fuel[2], s.afr, s.egt, s.knock, h.warned, h.harmed, h.most, flat.warned);
        }
        std::fflush(stdout);
        const std::string who = name;
        Check(std::abs(a.power / n.power - 1.1) < .03, who + ": Aggressive makes about a tenth more than Normal");
        Check(e.power < n.power * .93 && e.power > n.power * .7 && e.use / e.power <= n.use / n.power * 1.001, who + ": Eco gives power away for the consumption");
        Check(n.knock <= dyno::kKnockShown && e.knock <= dyno::kKnockShown && e.afr <= dyno::kLeanAfr * (p.diesel ? 9 : 1), who + ": the safe maps are safe");
        Check(dyno::Warnings(p, normal) <= dyno::Warnings(p, full) + 1e-9, who + ": Normal is as green as the tuner's map");
        Check(dyno::WithMode(eco, p, dyno::kNormal) == normal && dyno::WithMode(normal, p, dyno::kWhole).ignition == full.ignition, who + ": from any map to any other");
        const Hot hard = Race(p, full), calm = Race(p, normal), lean = Race(p, eco);
        Check(std::abs(hard.warned - 1.5) < .02 && std::abs(hard.harmed - 2) < .02, who + ": 90 s of hard driving, a warning, the harm at 120");
        Check(std::abs(Race(p, full, 60, {}, true).harmed - 2) < .02, who + ": flat out all the way");
        Check(calm.warned < 0 && lean.warned < 0 && Race(p, normal, 60, {}, true).warned < 0, who + ": Normal and Eco last a race");
        EngineHeat after = hard.heat;
        double rest = 0;
        for (; !after.Rested() && rest < 20; rest += .2) after = Race(p, normal, .2, after).heat;
        std::printf("               rested after %.1f minutes on Normal\n", rest);
        Check(rest < 5, who + ": Normal cools the engine");
        const auto worn = [&](const dyno::Map& m) { return wear::After({}, p, &m, {100, 0}); };
        Check(worn(full).engine > 1.5 * worn(normal).engine && worn(full).turbo >= worn(normal).turbo, who + ": Aggressive wears the engine faster");
        // At the wheel
        TrimSetup setup;
        setup.has.fill(true);
        const std::pair<dyno::Parts, dyno::Map> tune{p, dyno::Raced(full, p)};
        dyno::Trim trim;
        trim.boost = -1, trim.fuel = 4 /* from a replay of before v204 */, trim.ignition = -3, trim.pops = 2;
        trim = TurnedTrim(trim, setup, &tune, kTrimMap, -1);
        Check(trim.mode == dyno::kNormal && !trim.boost && !trim.fuel && !trim.ignition && trim.pops == 2, who + ": a map takes the place of what was turned by hand");
        Check(dyno::Trimmed(tune.second, p, trim).boost10 == normal.boost10 && dyno::Trimmed(tune.second, p, trim).fuel == normal.fuel, who + ": the same map as from the garage");
        const double given = dyno::TrimPower(p, tune.second, trim, p.ZoneRpm(3));
        Check(given < .97 && given > .8, who + ": and the engine feels it");
        const auto text = TrimTextOf(setup, &tune, trim, kTrimMap);
        std::printf("               %s | %s\n", text.Key().c_str(), text.detail.c_str());
        Check(text.Key().find(">MAP NORMAL") != std::string::npos, who + ": the banner names it");
        trim = TurnedTrim(trim, setup, &tune, kTrimMap, -1), trim = TurnedTrim(trim, setup, &tune, kTrimMap, -1);
        Check(trim.mode == dyno::kEco, who + ": Eco is the last one");
        for (int i = 0; i < 3; i++) trim = TurnedTrim(trim, setup, &tune, kTrimMap, 1);
        Check(trim.mode == dyno::kWhole && std::abs(dyno::TrimPower(p, tune.second, trim, p.ZoneRpm(3)) - 1) < 1e-6, who + ": back on Aggressive");
        { // the four maps of v197 and later: Aggressive has all of the power, whatever Normal is, and pays for it
            dyno::Map shared = full;
            shared.boost10 = normal.boost10, shared.ignition = normal.ignition, shared.fuel = normal.fuel, shared.modes = true, shared.parts = p.Key();
            const dyno::Map four = dyno::Together(shared, p, shared, nullptr, dyno::kNormal);
            const auto in = [&](const dyno::Map& m, int mode) { return dyno::WithMode(m, p, mode); };
            const auto hot = in(four, dyno::kAggressive), day = in(four, dyno::kNormal), thrift = in(four, dyno::kEco);
            const dyno::Map best = dyno::BestCleanMap(p, 77);
            const Seen h = Look(p, hot), d = Look(p, day), b = Look(p, best);
            std::printf("               four maps: normal %.0f%%, aggressive %.0f%% of the best\n", d.power / b.power * 100, h.power / b.power * 100);
            Check(hot.mode == dyno::kAggressive && std::abs(h.power / b.power - 1) < .001 && h.power > d.power && h.power > Look(p, thrift).power * 1.1, who + ": Aggressive has all of it");
            Check(h.knock <= dyno::kKnockShown && std::string(dyno::ModeName(hot)) == "AGGRESSIVE", who + ": without knock");
            const Hot race = Race(p, hot), calmly = Race(p, day);
            std::printf("               aggressive warned %.1f harmed %.1f; engine wear x%.1f, turbo x%.1f, fuel x%.1f\n", race.warned, race.harmed, worn(hot).engine / worn(day).engine, p.Turbo() ? worn(hot).turbo / worn(day).turbo : 0, dyno::Thirst(hot));
            Check(std::abs(race.warned - 1.5) < .02 && std::abs(race.harmed - 2) < .02 && calmly.warned < 0, who + ": Aggressive lasts two minutes");
            { // a minute on it and a minute on Normal goes on for ever; and an easy foot gives the time back
                EngineHeat turns;
                for (int i = 0; i < 10; i++) turns = Race(p, i % 2 ? day : hot, 1, turns).heat;
                Check(turns.harm == 0 && !turns.Danger(), who + ": by turns with Normal");
                EngineHeat easy = Race(p, hot, 3).heat;
                const double before = easy.harm;
                for (int s = 0; s < 1800 * 3; s++) easy.Step(1 / 30., {.3, .5, 100}, &p, &hot);
                Check(easy.pushed == 0 && before > 50 && easy.harm < before + 7, who + ": an easy foot");
            }
            Check(worn(hot).engine > 3.5 * worn(day).engine && (!p.Turbo() || worn(hot).turbo > 2.5 * worn(day).turbo) && dyno::Thirst(hot) > 1.3 && dyno::Thirst(day) == 1 && dyno::Thirst(thrift) == 1, who + ": the price");
            // The same map in the player's own tables has no such price.
            dyno::Map mine = shared;
            mine.boost10 = best.boost10, mine.ignition = best.ignition, mine.fuel = best.fuel;
            dyno::SetTables(mine, p, dyno::TablesOf(p, mine));
            const auto all = dyno::Together(shared, p, shared, &mine, dyno::kAdvanced), own = in(all, dyno::kAdvanced);
            const Hot safe = Race(p, own);
            Check(!dyno::Hardness(own) && dyno::Thirst(own) == 1 && worn(own).engine < 1.6 * worn(day).engine && safe.harmed < 0, who + ": a clean Advanced map is safe");
            Check(Look(p, own).power > .97 * b.power, who + ": and as strong");
            // On the D-pad: up is further, and what the car does not have is passed over.
            for (const bool advanced : {false, true}) {
                const std::pair<dyno::Parts, dyno::Map> at{p, in(advanced ? all : four, dyno::kEco)};
                dyno::Trim t;
                std::vector<int> seen{dyno::kEco};
                for (int i = 0; i < 5; i++) if (const auto next = TurnedTrim(t, setup, &at, kTrimMap, 1); next != t) t = next, seen.push_back(t.mode);
                Check(seen == (advanced ? std::vector<int>{dyno::kEco, dyno::kNormal, dyno::kAggressive, dyno::kAdvanced} : std::vector<int>{dyno::kEco, dyno::kNormal, dyno::kAggressive}), who + ": the order on the D-pad");
                for (int i = 0; i < 5; i++) t = TurnedTrim(t, setup, &at, kTrimMap, -1);
                Check(t.mode == dyno::kEco, who + ": and back down");
            }
            // The file: as it was, and one of a version that knew three.
            const auto path = std::filesystem::temp_directory_path() / ("gt2-four-maps-" + who.substr(0, 2) + ".txt");
            std::filesystem::remove(path), dyno::SetStore(path);
            const auto id = dyno::Save(dyno::SetMode(all, dyno::kAggressive));
            dyno::SetStore(path);
            const auto read = dyno::CurrentMap(id, p);
            Check(read.mode == dyno::kAggressive && read.sets && read.sets->at[3].rows == all.sets->at[3].rows && read.ignition == hot.ignition, who + ": Aggressive from the file");
            dyno::Save(dyno::SetMode(all, dyno::kNormal));
            std::string line, file;
            { std::ifstream f(path); while (std::getline(f, line)) file += line.substr(0, line.find(" hot ")) + "\n"; }
            Check(file.find(" done") != std::string::npos && file.find(" hot ") == std::string::npos, who + ": the older file");
            std::ofstream(path) << file;
            dyno::SetStore(path);
            const auto older = dyno::CurrentMap(uint16_t(id + 1), p);
            Check(older.sets && older.mode == dyno::kNormal && older.boost10 == day.boost10 && older.sets->at[3].rows == all.sets->at[3].rows && older.sets->at[0].tables, who + ": a file of before v204 gets its Aggressive");
            dyno::SetStore({}), std::filesystem::remove(path);
        }
        // The pit crew's sums
        wear::PitCrew crew({{}, p, tune.second, 0, 20000, 100000});
        crew.Overheated(300, 5);
        wear::Causes causes;
        const auto cooked = crew.At(10, &causes);
        Check(causes.heat && cooked.engine > .08 && cooked.engine < .12 && (!p.Turbo() || cooked.turbo > .08), who + ": five minutes too long cost about a tenth of the engine");
    }
    { // the store: cars mapped by the tuner before there were three maps have them for nothing and keep their power
        const auto path = std::filesystem::temp_directory_path() / "gt2-map-modes.txt";
        std::ofstream(path) << "1 6 6 6 6 6 15 18 19 20 21 8 9 10 11 12 0 77 93 4 4 0 1 0\n2 6 6 6 6 6 15 18 19 20 21 8 9 10 11 12 0 77 0 0 4 0 1 0\n3 9 9 9 9 9 15 18 19 20 21 8 9 10 11 12 0 77 90 4 4 0 0 0 smoke 2\n";
        dyno::SetStore(path);
        Check(dyno::Find(1)->modes && dyno::Find(1)->mode == dyno::kWhole && dyno::Find(3)->modes && dyno::Find(3)->smoke == 2, "the tuner's old maps");
        Check(!dyno::Find(2)->modes && dyno::Raced(*dyno::Find(2), small) == *dyno::Find(2), "a map of the player's own stays as it is");
        dyno::Map map = *dyno::Find(1);
        map.mode = dyno::kEco;
        const auto eco = dyno::Save(map);
        map.modes = false, map.mode = dyno::kNormal, map.smoke = 1;
        const auto locked = dyno::Save(map);
        dyno::SetStore(path);
        Check(dyno::Find(eco)->mode == dyno::kEco && dyno::Find(eco)->modes && !dyno::Find(eco)->jets, "Eco from the file");
        Check(dyno::Find(locked)->mode == dyno::kNormal && !dyno::Find(locked)->modes && dyno::Find(locked)->smoke == 1, "locked on Normal from the file");
        dyno::Parts other = small;
        other.cams = true;
        const auto fresh = dyno::CurrentMap(eco, other);
        Check(fresh.modes && fresh.mode == dyno::kEco && !dyno::CurrentMap(locked, other).mode, "new parts: the switch stays, the map is a new one");
        dyno::Parts jets = small; // A carburettor car has the one map, whatever its save says
        jets.carburettor = true;
        map.parts = jets.Key(), map.modes = true;
        for (const int mode : {dyno::kWhole, dyno::kNormal, dyno::kEco}) {
            map.mode = mode;
            bool saved = false;
            const auto one = dyno::CurrentMap(dyno::Save(map), jets, 0, &saved);
            Check(saved && !one.modes && !one.mode && !EngineHeat::Hard(&one) && dyno::Raced(one, jets).ignition == map.ignition, "jets have one map");
        }
        dyno::SetStore({});
        std::filesystem::remove(path);
    }
    { // the warning
        const auto shown = [](bool hot) { ManifoldWarning w; int steps = 0; for (int s = 0; s < 1800; s++) w.Step({}, true, 1, .5f, hot), steps += w.Shown(); return steps; };
        Check(shown(false) == 0 && shown(true) > 300, "Danger to Manifold when it overheats");
        EngineHeat knock;
        for (int s = 0; s < 60; s++) knock.Step(1 / 30., {1, .8, 150, 0, 12.5, true}, &na, nullptr);
        Check(!knock.Danger(), "a short knock is no danger");
        for (int s = 0; s < 1800; s++) knock.Step(1 / 30., {1, .8, 150, 0, 12.5, true}, &na, nullptr);
        Check(knock.Danger(), "a knock that goes on is");
    }
    std::cout << "map mode checks passed\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; } }
