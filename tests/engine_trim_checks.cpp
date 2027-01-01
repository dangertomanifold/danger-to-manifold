// The settings turned at the wheel (dyno::Trim, sim::EngineTrim): what they do to the engine, its wear and the car. argv[1] = the assets folder,
// argv[2] = the disc, for the races.
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>

#include "../tools/gt2game/trim_board.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "game/sim/race_sim.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/pit_work.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"
using namespace gt2;
using namespace gt2game;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

// Races of one car on the disc's own course: the same trims at the same steps give the same race, and without them the car is as it was built.
static void CheckRaces(const char* path) {
    DiscImage disc(path);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    const uint32_t id = PackCarId("n2rnn");
    CarConfig config = CatalogueCarConfig(tables, id).value();
    if (const int row = career::PartRow(tables, 0x26, id); row >= 0) config.tractionControl = uint16_t(row);
    RaceData data;
    LoadRaceTrack(disc, vol, "test_in2", options, data);
    AddCarRecord(vol, tables, id, config, 0, data);
    sim::EngineTrim none, more, less;
    none.torque.fill(0x1000), more.torque.fill(0x1300), less.torque.fill(0x0A00);
    more.boost = 0x1300, more.spoolRpm = 200, more.antilag = 2, more.pops = 2, more.tcsFalloff10 = 0, less.boost = 0x800, less.spoolRpm = -200;
    struct End { std::vector<uint8_t> body; int speed = 0; };
    const auto drive = [&](const std::vector<std::pair<int, sim::EngineTrim>>& trims, int steps, std::shared_ptr<const sim::PartThrottle> part = nullptr, int pedal = 4096) {
        auto race = std::make_unique<sim::RaceSim>();
        RaceOptions race1;
        race1.countdown = false;
        SetupRace(*race, data, 1, race1);
        if (part) race->SetPartThrottle(0, part);
        size_t next = 0;
        for (int k = 0; k < steps; k++) {
            for (; next < trims.size() && trims[next].first <= k; next++) race->TrimEngine(0, trims[next].second);
            sim::PadRecord pad{};
            pad.flags = 7, pad.throttle = uint16_t(pedal);
            race->Step(&pad);
        }
        const sim::CarBody& b = race->CarAt(0).body;
        const auto* bytes = reinterpret_cast<const uint8_t*>(&b);
        return End{{bytes, bytes + sizeof b}, b.forwardSpeed};
    };
    const End stock = drive({}, 200), strong = drive({{0, more}}, 200), weak = drive({{0, less}}, 200);
    std::printf("after 200 steps: %.0f km/h as built, %.0f with more, %.0f with less\n", stock.speed / 4096. * 3.6, strong.speed / 4096. * 3.6, weak.speed / 4096. * 3.6);
    Check(strong.speed > stock.speed * 1.02 && weak.speed < stock.speed * .95, "the trims do not reach the wheels");
    Check(drive({{0, none}}, 200).body == stock.body, "an empty trim changes the race");
    Check(drive({{0, more}, {0, less}, {0, more}, {0, none}}, 200).body == stock.body, "a trim leaves something behind");
    Check(drive({{20, more}, {90, less}, {130, none}}, 200).body == drive({{20, more}, {90, less}, {130, none}}, 200).body, "a replay with trims is another race");
    Check(drive({{20, more}, {90, less}}, 200).body != stock.body, "trims on the move do nothing");
    // An ECU's own tables below full load: they count with the throttle half open and nowhere else.
    sim::PartThrottle flat, soft;
    for (auto* g : {&flat.charge, &flat.pedal, &soft.charge, &soft.pedal}) for (auto& row : *g) row.fill(0x1000);
    for (size_t k = 0; k + 1 < soft.pedal.size(); k++) soft.pedal[k].fill(0x0B00);
    const auto even = std::make_shared<const sim::PartThrottle>(flat), weaker = std::make_shared<const sim::PartThrottle>(soft);
    const End half = drive({}, 200, nullptr, 2048);
    Check(drive({}, 200, even, 2048).body == half.body && drive({}, 200, even).body == stock.body, "even tables change the race");
    Check(drive({}, 200, weaker).speed > stock.speed * .995, "part throttle counts flat out");
    const End slow = drive({}, 200, weaker, 2048);
    std::printf("half throttle: %.0f km/h, %.0f with weak cells\n", half.speed / 4096. * 3.6, slow.speed / 4096. * 3.6);
    Check(slow.speed < half.speed * .95 && drive({}, 200, weaker, 2048).body == slow.body, "the cells of part throttle do not reach the wheels");
}

int main(int argc, char** argv) {
    try {
        Check(argc > 1, "assets");
        const std::string assets = argv[1];
        std::ifstream f(assets + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
        const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
        int cars = 0, turbos = 0, diesels = 0, carburettors = 0, antilags = 0, tcs = 0, knocked = 0;
        for (size_t i = 0; i < t.RowCount(kCarCatalogueTable); i++) {
            uint32_t id = 0;
            std::memcpy(&id, t.Row(kCarCatalogueTable, i).data(), 4);
            const auto sold = id ? CatalogueCarConfig(t, id) : std::nullopt;
            if (!sold) continue;
            const std::string name = UnpackCarId(id) + ": ";
            CarConfig c = *sold;
            const auto fit = [&](int kind, uint16_t& to) { if (const int row = career::PartRow(t, kind, id); row >= 0) to = uint16_t(row); };
            fit(6, c.computer), fit(0x30, c.turboKit), fit(0x10, c.intercooler), fit(0x26, c.tractionControl);
            c.pad82 = dyno::kNoMap;

            // The car's own bits: independent, and the fuel parts next to them stay.
            CarConfig bits = c;
            fuel::Fit(bits, fuel::kFuel, 2), fuel::Fit(bits, fuel::kIgnition, 1);
            fuel::FitController(bits, true), fuel::SwitchTcs(bits, false), fuel::SetPops(bits, 2), fuel::OpenValve(bits, false);
            Check(fuel::ControllerFitted(bits) && fuel::TcsOff(bits) && fuel::Pops(bits) == 2 && fuel::ValveShut(bits) && fuel::Fitted(bits, fuel::kFuel) == 2 && fuel::Fitted(bits, fuel::kIgnition) == 1, name + "its bits");
            fuel::FitController(bits, false), fuel::SwitchTcs(bits, true), fuel::SetPops(bits, -1), fuel::OpenValve(bits, true);
            Check(fuel::ControllerOwned(bits) && !fuel::ControllerFitted(bits) && !fuel::TcsOff(bits) && fuel::Pops(bits) == -1 && !fuel::ValveShut(bits) && fuel::Fitted(bits, fuel::kFuel) == 2, name + "its bits, off");

            const auto gains = TcsFalloffGains(t, c);
            const auto built = [&](CarConfig v) { sim::CarParams p{}; career::BuildMenuRecord(t, v, p); return p; };
            if (!gains.empty()) {
                tcs++;
                for (size_t level = 1; level <= gains.size(); level++) {
                    CarConfig v = c;
                    v.tcsLevel = uint8_t(level);
                    Check(built(v).tcsFalloffGain10 == gains[level - 1], name + "TCS as the garage sets it");
                    fuel::SwitchTcs(v, false);
                    Check(built(v).tcsFalloffGain10 == 0, name + "TCS off");
                }
            }
            if (!dyno::Active(id, c)) continue;
            cars++;
            const dyno::Parts p = DynoPartsOf(t, c);
            const dyno::Map m = [&] { auto own = dyno::RunningMap(c, p); return own; }();
            turbos += p.Turbo(), diesels += p.diesel, carburettors += p.carburettor, antilags += dyno::AntilagFits(p);
            Check(!dyno::IgnitionTrims(p) || (p.computer && !p.diesel && !p.carburettor), name + "ignition without a spark or an ECU");
            Check(dyno::Trimmed(m, p, {}) == m, name + "no trim changes the map");
            const int most = dyno::PeakBoost10(m); // replays of before v204 have boost, ignition and fuel turned by hand
            const struct { int low, high; } range{p.Turbo() ? -(most - std::min(most, std::max(3, (most + 1) / 2))) : 0, p.Turbo() ? std::max(0, dyno::BoostLimit10(p) - most) : 0};
            const auto torque = [&](const dyno::Trim& trim) { return dyno::TrimPower(p, m, trim, p.ZoneRpm(3)); };
            const auto peak = [&](const dyno::Trim& trim) { return dyno::PeakBoost10(dyno::Trimmed(m, p, trim)); };
            Check(torque({}) == 1 && torque({.pops = 2}) == 1 && torque({.tcs = 0}) == 1, name + "pops or TCS cost power");
            if (range.low < 0) Check(torque({.boost = range.low}) < 1 && peak({.boost = range.low}) == dyno::PeakBoost10(m) + range.low, name + "less boost, no less power");
            if (range.high > 0) Check(peak({.boost = range.high}) == dyno::BoostLimit10(p) && dyno::Trimmed(m, p, {.boost = range.high + 5}) == dyno::Trimmed(m, p, {.boost = range.high + 5}), name + "the kit's limit");
            if (dyno::IgnitionTrims(p)) {
                Check(torque({.ignition = -10}) < 1, name + "ten degrees less cost nothing");
                // Knock from too much boost goes away with less ignition, and the engine wears less.
                dyno::Trim hot{.boost = range.high, .fuel = -6};
                const auto knock = [&](const dyno::Trim& trim) { double k = 0; for (int z = 0; z < dyno::kZones; z++) k = std::max(k, dyno::RaceKnock(p, dyno::Trimmed(m, p, trim), z)); return k; };
                if (knock(hot) > 1) {
                    knocked++;
                    dyno::Trim retarded = hot;
                    retarded.ignition = -10;
                    Check(knock(retarded) < knock(hot), name + "retard leaves the knock");
                    wear::PitCar car;
                    car.parts = p, car.map = m, car.peakNm = 300, car.price = 20000, car.money = 100000;
                    wear::PitCrew kept(car), saved(car), split(car);
                    kept.Trim(hot, 0), saved.Trim(retarded, 0);
                    wear::Causes knocks;
                    const double worn = kept.At(8, &knocks).engine, spared = saved.At(8).engine;
                    Check(knocks.knock && spared < worn, name + "retard does not spare the engine");
                    split.Trim(hot, 0), split.Trim(retarded, 4);
                    Check(split.At(8).engine > spared && split.At(8).engine < worn, name + "half the race on each: " + std::to_string(worn) + ", " + std::to_string(spared) + ", " + std::to_string(split.At(8).engine));
                }
            }
            if (dyno::AntilagFits(p)) {
                Check(dyno::Trimmed(m, p, {.antilag = 2}).antilag == 2, name + "antilag");
                if (p.turboStage) {
                    wear::PitCar car;
                    car.parts = p, car.map = m, car.peakNm = 300, car.price = 20000, car.money = 100000;
                    wear::PitCrew off(car), rally(car);
                    off.Trim({.antilag = 0}, 0), rally.Trim({.antilag = 2}, 0);
                    Check(rally.At(50).turbo > off.At(50).turbo, name + "antilag wears no turbo");
                }
            } else Check(dyno::Trimmed(m, p, {.antilag = 2}).antilag == 0, name + "antilag without the parts");

            // The car: an empty trim changes nothing, pops and antilag reach the ECU's flags and leave the clutch's alone, a power cap holds.
            for (const bool capped : {false, true}) {
                CarConfig v = c;
                if (capped) SetPowerCap(v, 100);
                sim::CarParams params = built(v);
                auto body = std::make_unique<sim::CarBody>(), was = std::make_unique<sim::CarBody>();
                std::memset(static_cast<void*>(body.get()), 0, sizeof *body);
                sim::SetupEngine(*body, params, 0);
                std::memcpy(static_cast<void*>(was.get()), body.get(), sizeof *body);
                sim::EngineTrim none;
                none.torque.fill(0x1000);
                sim::ApplyEngineTrim(*body, params, none);
                Check(std::memcmp(body.get(), was.get(), sizeof *body) == 0, name + "an empty trim changes the car");
                body->ecuFlags |= sim::kClutchSlips;
                sim::EngineTrim more = none;
                more.torque.fill(0x1400), more.antilag = 1, more.pops = 2, more.tcsFalloff10 = 0;
                sim::ApplyEngineTrim(*body, params, more);
                Check(sim::EcuAntilag(body->ecuFlags) == 1 && sim::EcuPops(body->ecuFlags) == 2 && (body->ecuFlags & sim::kClutchSlips) && body->tcsFalloffGain == 0, name + "the ECU's flags");
                for (int k = 0; k < body->engineTorqueCount; k++) if (!capped) Check(body->engineTorqueYs[k] >= was->engineTorqueYs[k] - 1, name + "more torque asked, less made");
                if (capped) { // as SetupEngine left it, give or take the rounding between two samples
                    const auto most = [](const sim::CarBody& b) { int64_t top = 0; for (int k = 0; k < b.engineTorqueCount; k++) if (int64_t(b.engineTorqueXs[k]) * 60 >> 12 <= b.revLimitRpm) top = std::max(top, int64_t(b.engineTorqueYs[k]) * (int64_t(b.engineTorqueXs[k]) * 60 >> 12) / 28067); return top; };
                    Check(most(*body) <= std::max<int64_t>(most(*was), 100) + 3, name + "over the cap: " + std::to_string(most(*was)) + " -> " + std::to_string(most(*body)) + " PS");
                }
            }

            // The player's steps and the banner.
            TrimSetup setup;
            setup.has.fill(true), setup.tcsGains = gains, setup.tcs = gains.empty() ? 0 : 1;
            const std::pair<dyno::Parts, dyno::Map> tune{p, m};
            for (int item = 0; item < kTrimItems; item++) {
                dyno::Trim trim;
                for (const int by : {1, -1, -1, 1}) {
                    for (int n = 0; n < 40; n++) trim = TurnedTrim(trim, setup, &tune, item, by);
                    const auto text = TrimTextOf(setup, &tune, trim, item);
                    Check(text.items.size() == size_t(kTrimItems) && text.items[size_t(item)].second, name + "the banner");
                    if (cars == 1) Check(TrimBoard(text).size() == size_t(gt2view::Hud::kBannerW * gt2view::Hud::kBannerH), "the board");
                }
                Check(trim.boost <= range.high && trim.boost >= range.low && !trim.boost && !trim.ignition && !trim.fuel, name + "out of range");
            }
        }
        // The traction control alone, on a car without a map.
        TrimSetup only;
        only.has[kTrimTcs] = true, only.tcsGains = {5, 10, 15}, only.tcs = 2;
        dyno::Trim trim = TurnedTrim({}, only, nullptr, kTrimTcs, 1);
        Check(trim.tcs == 3 && TurnedTrim(trim, only, nullptr, kTrimTcs, 1) == trim && TrimTextOf(only, nullptr, trim, kTrimTcs).items.size() == 1, "TCS without a map");
        only.tcsGains.assign(50, 5), only.tcs = 0, trim = {};
        std::string way;
        for (const int by : {1, 1, 1, 1, -1, -1, -1, -1}) trim = TurnedTrim(trim, only, nullptr, kTrimTcs, by), way += std::to_string(trim.tcs) + " ";
        Check(way == "1 5 10 15 10 5 1 0 ", "the steps of the TCS: " + way);
        for (int n = 0; n < 5; n++) trim = TurnedTrim(trim, only, nullptr, kTrimTcs, -1);
        Check(trim.tcs == 0 && TrimTextOf(only, nullptr, trim, kTrimTcs).items[0].first == "TCS OFF", "TCS off");
        for (const int item : {kTrimAbs, kTrimEsp}) { // on and off, each for itself, and only where the car has it
            TrimSetup aid;
            aid.has[size_t(item)] = true;
            const std::string what = item == kTrimAbs ? "ABS" : "ESP";
            const dyno::Trim off = TurnedTrim({}, aid, nullptr, item, -1);
            Check(TrimTextOf(aid, nullptr, {}, item).items.size() == 1 && TrimTextOf(aid, nullptr, {}, item).items[0].first == what + " ON" && TrimTextOf(aid, nullptr, off, item).items[0].first == what + " OFF", what + " says it");
            Check(!(off == dyno::Trim{}) && TurnedTrim(off, aid, nullptr, item, -1) == off && TurnedTrim(off, aid, nullptr, item, 1) == dyno::Trim{}, what + " off and on");
            Check(aid.Abs(off) == (item != kTrimAbs) && aid.Esp(off) == (item != kTrimEsp), what + " alone");
        }
        std::printf("engine trims: %d cars, %d turbos, %d diesels, %d on carburettors, %d with antilag, %d with TCS, %d made to knock\n", cars, turbos, diesels, carburettors, antilags, tcs, knocked);
        Check(cars > 300 && turbos > 100 && antilags > 20 && tcs > 100 && knocked > 20, "too few cars checked");
        if (argc > 2) CheckRaces(argv[2]);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
