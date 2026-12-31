// The launch control, the flat shift and the boost by gear of an ECU's map. argv[1] = the assets folder, argv[2] = a folder for pictures and maps,
// argv[3] = the disc, for the races.
#include "../tools/gt2game/dyno_page.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "game/sim/race_sim.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/chassis_wear.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
using namespace gt2;
using namespace gt2game;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static CarConfig Tuned(const CarParamTables& t, uint32_t car, int stage) {
    CarConfig c = CatalogueCarConfig(t, car).value();
    if (const int row = career::PartRow(t, 6, car); row >= 0) c.computer = uint16_t(row);
    if (const int row = stage ? career::PartRow(t, 0x2D + stage, car) : -1; row >= 0) {
        c.turboKit = uint16_t(row);
        const auto r = t.Row(kTableTurboKit, c.turboKit);
        c.turboBoost10 = r[10], c.turboSpoolRpm100 = r[11], c.turboSpoolRate10 = r[12];
    }
    c.pad82 = dyno::kNoMap;
    return c;
}

static void Races(const char* path, const char* id, int stage) {
    DiscImage disc(path);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    const uint32_t car = PackCarId(id);
    struct Run { double to50 = 0, to100 = 0, to150 = 0, held = 0, floor = 0, spin = 0, low = 9, shift = 0; std::vector<uint8_t> body; };
    const auto drive = [&](const std::function<void(dyno::Map&)>& set, bool print = true, bool driver = false) {
        CarConfig config = Tuned(tables, car, stage);
        const auto parts = DynoPartsOf(tables, config);
        dyno::Map map = dyno::SafeMap(parts, 0, 0);
        map.parts = parts.Key(), set(map), dyno::Clamp(map, parts);
        config.pad82 = dyno::Save(map);
        RaceData data;
        LoadRaceTrack(disc, vol, "test_in2", options, data);
        AddCarRecord(vol, tables, car, config, 0, data);
        auto race = std::make_unique<sim::RaceSim>();
        RaceOptions how;
        how.aiPlayer = driver;
        SetupRace(*race, data, 1, how);
        Run r;
        int go = -1, in = 0, shifts = 0;
        for (int k = 0; k < 2400 && !r.to150; k++) {
            sim::PadRecord pad{};
            pad.flags = 7, pad.throttle = 4096;
            race->Step(&pad);
            const auto& b = race->CarAt(0).body;
            const double v = b.forwardSpeed / 4096. * 3.6;
            if (go < 0) { if (v > .5) go = k; else r.held = b.engineRpm, r.floor = b.downshiftFloorRpm + 500; continue; }
            const double s = (k - go) / 30.;
            if (!r.to50) r.spin = std::max(r.spin, -std::min(b.wheels[0].slipRatio, b.wheels[2].slipRatio) / 4096.);
            if (v >= 50 && !r.to50) r.to50 = s;
            if (v >= 100 && !r.to100) r.to100 = s;
            if (v >= 150 && !r.to150) r.to150 = s;
            if (b.clutchState == 3) in++, r.low = std::min(r.low, sim::EngineCharge(b) / 4096.);
            else if (in) shifts++, r.shift += in / 30., in = 0;
        }
        if (shifts) r.shift /= shifts;
        const auto* bytes = reinterpret_cast<const uint8_t*>(&race->CarAt(0).body);
        r.body.assign(bytes, bytes + sizeof(sim::CarBody));
        if (print) std::printf("held %4.0f rpm, 0-50 %.2f, 0-100 %.2f, 0-150 %.2f s, slip %.2f, shift %.3f s, charge in it %.2f\n", r.held, r.to50, r.to100, r.to150, r.spin, r.shift, r.low);
        return r;
    };
    std::printf("%s, turbo %d\n  as it was:    ", id, stage);
    const Run plain = drive([](auto&) {});
    for (int rpm = 30; rpm <= 70; rpm += 20) {
        std::printf("  launch %d:  ", rpm * 100);
        const Run r = drive([&](auto& m) { m.launch = true, m.launch100 = rpm; });
        Check(r.to100 > 0 && r.held < std::max(rpm * 100., r.floor) + 250, "the engine does not wait at the limit");
    }
    std::printf("  flat shift:   ");
    const Run flat = drive([](auto& m) { m.flatShift = true; });
    Check(flat.to150 <= plain.to150 && flat.shift <= plain.shift, "a flat shift is no quicker");
    if (stage) {
        Check(flat.low > plain.low + .3, "the turbo is let go in a flat shift");
        std::printf("  half boost, 1: ");
        const Run soft = drive([](auto& m) { m.gearCut = {50, 0, 0, 0, 0, 0}; });
        std::printf("  half boost:    ");
        const Run all = drive([](auto& m) { m.gearCut.fill(50); });
        // by the 100 km/h: at half the boost the straight of test_in2 ends before 150
        Check(plain.to100 > 0 && soft.to100 > plain.to100 && all.to100 > soft.to100 && soft.spin <= plain.spin + .02, "the boost by gear does nothing");
    }
    const auto own = [](auto& m) { m.launch = m.flatShift = true, m.launch100 = 30; };
    std::printf("  B-Spec driver: ");
    const Run his = drive([](auto&) {}, true, true);
    std::printf("  with the three:");
    const Run with = drive(own, true, true);
    Check(his.to100 > 0 && with.to100 > 0 && with.to100 < his.to100 * 1.25, "the AI does not get away");
    Check(drive([](auto& m) { m.launch100 = 40; }, false).body == plain.body, "a launch control that is off changes the car");
}

// What a dead coil does out on the road (RaceSim::ChangeEngine and Misfire), to the player's car and to a rival's.
void Faults(const char* path, const char* id, bool rival) {
    DiscImage disc(path);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    const uint32_t car = PackCarId(id);
    struct Run { double limped = 0, top = 0; int revs = 0, shifts = 0, limit = 0, was = 0, sagged = 0, least = 100; bool blown = false; bool whole = true; std::vector<uint8_t> body; };
    const auto drive = [&](int how) { // 0 nothing, 1 limp mode from 7 s to 12 s, 2 misfires from 7 s to 12 s
        CarConfig config = Tuned(tables, car, 0);
        RaceData data;
        LoadRaceTrack(disc, vol, "test_in2", options, data);
        AddCarRecord(vol, tables, car, config, 0, data);
        auto race = std::make_unique<sim::RaceSim>();
        RaceOptions race_;
        race_.aiPlayer = rival;
        SetupRace(*race, data, 1, race_);
        const sim::CarBody start = race->CarAt(0).body;
        Run r;
        r.was = start.revLimitRpm, r.blown = start.boostCap != 0;
        for (int k = 0; k < 420; k++) {
            sim::PadRecord pad{};
            pad.flags = 7, pad.throttle = 4096;
            const auto& b = race->CarAt(0).body;
            if (how == 1 && k == 200) {
                sim::RaceSim::PitWork work;
                work.torque.fill(0xA00), work.limpRevs = wear::LimpRevs(r.was / 100, dyno::Diesel(PackCarId(id))) * 100, work.boost = 0;
                race->ChangeEngine(0, work), r.limit = b.revLimitRpm;
            } else if (how == 1 && k == 360) {
                sim::RaceSim::PitWork work;
                work.torque.fill(0x1000 * 0x1000 / 0xA00), work.limpEnds = true, work.boost = 0x1000;
                race->ChangeEngine(0, work);
                r.whole = std::abs(b.revLimitRpm - r.was) <= 600;
                for (int i = 0; i < b.engineTorqueCount; i++) r.whole = r.whole && std::abs(b.engineTorqueYs[i] - start.engineTorqueYs[i]) <= 4 + std::abs(start.engineTorqueYs[i]) / 500;
            } else if (how == 2 && k >= 200 && k <= 360) race->Misfire(0, k < 360 && k % 5 < 3);
            if (how == 3 && k == 60) race->Surge(0, 80);
            const int gear = b.gear;
            race->Step(&pad);
            if (k > 230 && k < 360) r.shifts += b.gear != gear;
            if (how == 3 && k > 200 && k < 360) r.sagged = std::max<int>(r.sagged, b.boostSag), r.least = std::min<int>(r.least, b.boostSag);
            if (k > 260 && k < 360) r.revs = std::max<int>(r.revs, b.engineRpm);
            if (k == 359) r.limped = b.forwardSpeed / 4096. * 3.6;
        }
        r.top = race->CarAt(0).body.forwardSpeed / 4096. * 3.6;
        const auto* bytes = reinterpret_cast<const uint8_t*>(&race->CarAt(0).body);
        r.body.assign(bytes, bytes + sizeof(sim::CarBody));
        return r;
    };
    const Run plain = drive(0), limp = drive(1), again = drive(1), cough = drive(2);
    std::printf("%s%s after 12 s: %.0f km/h, limp mode %.0f (%d rpm of %d, limit %d), misfires %.0f; after 14 s %.0f, %.0f, %.0f\n", id, rival ? " driven by the AI" : "", plain.limped, limp.limped, limp.revs, limp.was, limp.limit, cough.limped, plain.top, limp.top, cough.top);
    std::printf("%s %d gear changes in the limp mode\n", id, limp.shifts);
    Check(limp.shifts <= 6 && limp.limit == wear::LimpRevs(limp.was / 100, dyno::Diesel(PackCarId(id))) * 100 && limp.revs < limp.limit + 700 && limp.limped < plain.limped * .95 && limp.limped > 15, "the limp mode");
    Check(limp.whole, "the engine is not whole again after the scanner");
    Check(cough.limped < plain.limped - 1, "a misfire costs nothing");
    Check(limp.body == again.body, "a replay is another race");
    const Run waver = drive(3), same = drive(3);
    std::printf("%s a wavering turbo: %d..%d%% short, %.1f km/h after 12 s against %.1f\n", id, waver.least, waver.sagged, waver.limped, plain.limped);
    Check(waver.sagged > 60 && waver.least < 25 && waver.body == same.body && (waver.blown ? waver.limped < plain.limped - .3 : std::abs(waver.limped - plain.limped) < .01), "a wavering boost");
}

// Worn tyres and brakes (RaceSim::SetChassis): stops from 160 km/h, and laps of the AI on a real course.
void Chassis(const char* path, const char* id) {
    DiscImage disc(path);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    const uint32_t car = PackCarId(id);
    using Worn = sim::RaceSim::Chassis;
    struct Run { std::vector<double> stops; int heat = 0, fade = 0; std::vector<uint8_t> body; double km = 0; int slow = 0; double hop = 0; int air = 0; };
    const auto drive = [&](const char* course, std::optional<Worn> worn, bool ai, int steps) {
        RaceData data;
        LoadRaceTrack(disc, vol, course, options, data);
        AddCarRecord(vol, tables, car, Tuned(tables, car, 0), 0, data);
        auto race = std::make_unique<sim::RaceSim>();
        RaceOptions how;
        how.aiPlayer = ai;
        SetupRace(*race, data, 1, how);
        if (worn) race->SetChassis(0, *worn);
        Run r;
        bool braking = false;
        double metres = 0;
        for (int k = 0; k < steps; k++) {
            const auto& b = race->CarAt(0).body;
            const double v = b.forwardSpeed / 4096. * 3.6;
            sim::PadRecord pad{};
            pad.flags = 7;
            if (!ai) {
                if (!braking && v > 160) braking = true, metres = 0;
                else if (braking && v < 20) braking = false, r.stops.push_back(metres);
                pad.throttle = braking ? 0 : 4096, pad.brake = braking ? 4096 : 0;
                if (braking) metres += v / 3.6 / 30;
            }
            auto& place = race->CarAt(0).body.position;
            const int32_t x = place[0], y = place[1];
            race->Step(&pad);
            if (!ai) place[0] = x, place[1] = y; // a road without an end, as in grip_test.cpp
            r.heat = std::max(r.heat, race->BrakeHeat(0)), r.fade = std::max(r.fade, race->BrakeFade(0));
            r.km += std::abs(v) / 3.6 / 30 / 1000, r.slow += k > 600 && v < 20;
            for (const auto& wheel : race->CarAt(0).body.wheels) r.hop += std::pow(wheel.travelVelocity / 4096., 2) / steps, r.air += wheel.load == 0;
        }
        const auto* bytes = reinterpret_cast<const uint8_t*>(&race->CarAt(0).body);
        r.body.assign(bytes, bytes + sizeof(sim::CarBody));
        return r;
    };
    const chassis::Kit kit;
    const auto of = [&](const chassis::Wear& w) { return Worn{uint8_t(chassis::GripLoss(w.front, w.old)), uint8_t(chassis::GripLoss(w.rear, w.old)), uint8_t(chassis::BrakeLoss(w)), uint8_t(chassis::Judder(w)), chassis::FadeAt(w, kit)}; };
    const auto show = [&](const char* name, const Run& r) {
        std::printf("%s %-14s", id, name);
        for (double m : r.stops) std::printf(" %.0f", m);
        std::printf(" m, brakes up to %d degrees, fade %d%%\n", r.heat, r.fade);
    };
    const Run stock = drive("test_in2", {}, false, 1800), fresh = drive("test_in2", of({}), false, 1800), thin = drive("test_in2", of({0, 0, .95, .2}), false, 1800), warped = drive("test_in2", of({0, 0, 0, 1}), false, 1800), bald = drive("test_in2", of({1, 1, 0, 0}), false, 1800), again = drive("test_in2", of({0, 0, .95, .2}), false, 1800);
    show("untouched", stock), show("new", fresh), show("worn pads", thin), show("warped discs", warped), show("bald tyres", bald);
    for (int loss : {35, 50, 65}) { const Run r = drive("test_in2", Worn{0, 0, uint8_t(loss), 0, 0}, false, 900); std::printf("%d%% less brake:", loss); for (double m : r.stops) std::printf(" %.0f", m); std::printf("\n"); }
    for (const char* course : {"autumn", "laguna", "seattle"}) { const Run a = drive(course, of({}), true, 9000); std::printf("%s on %s: %.1f km in 5 minutes of the AI, new brakes up to %d degrees, fade %d%%\n", id, course, a.km, a.heat, a.fade); }
    Check(!stock.stops.empty() && !fresh.stops.empty() && std::abs(fresh.stops[0] - stock.stops[0]) < .5, "new brakes are not the old ones");
    Check(!thin.stops.empty() && thin.stops[0] > fresh.stops[0] * 1.06, "worn pads");
    Check(!bald.stops.empty() && bald.stops[0] > fresh.stops[0] * 1.08, "bald tyres");
    Check(thin.body == again.body, "a replay with worn brakes is another race");
    { // badly fitted in the backyard (gt2formats/backyard_events.h): a nuisance on the road, never more
        const auto loose = [&](chassis::Kit::Odd odd) { chassis::Kit k; k.odd = odd; Worn w = of({}); w.brakes = uint8_t(odd.brakes), w.more = chassis::SymptomsOf({}, k); return w; };
        const Run good = drive("autumn", of({}), true, 3600);
        for (const auto& [name, odd] : {std::pair<const char*, chassis::Kit::Odd>{"down on power", {5, 0, 0}}, {"rattle", {0, 45, 0}}, {"weak brakes", {0, 0, 25}}, {"everything", {10, 45, 35}}}) {
            const Run bad = drive("autumn", loose(odd), true, 3600), stop = drive("test_in2", loose(odd), false, 900);
            std::printf("%s, %s: %.3f km against %.3f, standing %d, stop %.0f m against %.0f\n", id, name, bad.km, good.km, bad.slow, stop.stops.empty() ? 0 : stop.stops[0], fresh.stops[0]);
            Check(bad.body != good.body && bad.km > good.km * .9 && bad.km < good.km * 1.01, std::string("badly fitted: ") + name);
        }
    }
    { // the parts beside the engine: a minute of the AI on each, and it still gets round
        chassis::Kit all;
        all.has = 255;
        const Run good = drive("autumn", of({}), true, 3600);
        for (int part = 0; part < chassis::kMore; part++)
            for (const bool diesel : {false, true}) {
                if (diesel && part != chassis::kPlugs) continue;
                all.diesel = diesel;
                chassis::Wear w;
                w.more[size_t(part)] = 1;
                Worn worn = of({});
                worn.more = chassis::SymptomsOf(w, all);
                const Run bad = drive("autumn", worn, true, 3600);
                std::printf("%s, %s gone: %.3f km against %.3f, standing %d, hops %.3f against %.3f, wheels in the air %d against %d\n", id, chassis::MoreName(part, diesel), bad.km, good.km, bad.slow, std::sqrt(bad.hop), std::sqrt(good.hop), bad.air, good.air);
                Check(bad.body != good.body || part == chassis::kDiff || (part == chassis::kCooler && !std::string(id).starts_with("nr34")), "it does nothing");
                Check(bad.km > good.km * .7 && bad.km < good.km * 1.01, "the AI with a worn part");
            }
    }
    for (const char* course : {"autumn", "laguna", "seattle"}) {
        try {
            const Run a = drive(course, {}, true, 5400), tyres = drive(course, Worn{13, 13, 0, 0, 0}, true, 5400), brakes = drive(course, Worn{0, 0, 41, 0, 70}, true, 5400), all = drive(course, of({1, 1, 1, 1}), true, 5400);
            std::printf("%s on %s, 3 minutes of the AI: %.2f km, worn tyres %.2f, worn brakes %.2f (%d degrees, fade %d%%), all of it gone %.2f; standing %d %d %d %d\n", id, course, a.km, tyres.km, brakes.km, brakes.heat, brakes.fade, all.km, a.slow, tyres.slow, brakes.slow, all.slow);
            Check(tyres.km < a.km && tyres.km > a.km * .85 && brakes.km > a.km * .85 && all.km > a.km * .7, "the AI cannot drive on worn parts");
        } catch (const std::out_of_range&) { std::printf("no course %s\n", course); }
    }
}

int main(int argc, char** argv) { try {
    Check(argc > 2, "assets folder, picture folder");
    std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    const std::string store = std::string(argv[2]) + "/start-maps.txt";
    std::remove(store.c_str()), dyno::SetStore(store);
    std::mt19937 rng(5);
    const std::function<double()> dice = [&] { return std::uniform_real_distribution<double>(0, 1)(rng); };
    const auto picture = [&](const DynoVisit& v, const char* name) {
        const auto px = v.Draw(50000, {});
        std::vector<uint8_t> b(px.size() * 4);
        std::memcpy(b.data(), px.data(), b.size()), WritePngRgba(std::string(argv[2]) + "/" + name, 1280, 720, b);
    };
    for (const auto& [id, stage] : {std::pair{"nr34n", 0}, {"zbc3n", 3}, {"h2s2n", 0}, {"zbd3n", 0}}) {
        const auto car = PackCarId(id);
        auto own = Tuned(t, car, stage);
        const auto parts = DynoPartsOf(t, own);
        DynoVisit v(t, car, own, id, dice);
        v.LoadBaseMap(), v.AskMode(), v.ChooseMode(1), v.EnterMode();
        const auto open = [&](int row, int first) { return v.OpenCells(row, first); };
        Check(open(DynoVisit::kLaunch, 0), "no launch control in the list");
        v.Change(1), v.MoveCell(1, 0, false);
        for (int i = 0; i < 3; i++) v.Change(1);
        Check(v.Map().launch && v.Map().launch100 > 20, "launch control");
        if (stage) picture(v, "start-launch.png");
        v.CloseMap();
        if (stage) picture(v, "start-list.png");
        Check(open(DynoVisit::kLaunch, 2), "no flat shift in the list");
        v.Change(1), v.CloseMap();
        Check(v.Map().flatShift, "flat shift");
        Check(open(DynoVisit::kGears, 0) == parts.Turbo(), "boost by gear is for turbos");
        if (parts.Turbo()) {
            for (int i = 0; i < 6; i++) v.Change(-1);
            v.MoveCell(1, 0, false);
            for (int i = 0; i < 3; i++) v.Change(-1);
            Check(v.Map().gearCut == std::array<int, 6>{30, 15, 0, 0, 0, 0}, "boost by gear");
            if (stage) picture(v, "start-gears.png");
            v.CloseMap();
        }
        // Into the store and back, and into the car.
        dyno::Map map = v.Map();
        const uint16_t number = dyno::Save(map);
        dyno::SetStore(store);
        const auto read = dyno::Find(number);
        Check(read && read->launch && read->launch100 == map.launch100 && read->flatShift && read->gearCut == map.gearCut && read->boost10 == map.boost10, "the store");
        own.pad82 = number;
        sim::CarParams p{};
        career::BuildMenuRecord(t, own, p);
        Check(p.reserved15E[16] == sim::kStartMark && p.reserved15E[17] == map.launch100 && p.reserved15E[18] == 1 && p.reserved15E[19] == map.gearCut[0], "the record");
        const auto wear = [&](const dyno::Map& m, bool start) { return wear::After({}, parts, &m, {5, 0, start}).clutch; };
        dyno::Map off = map;
        off.launch = false;
        Check(wear(map, true) > wear(off, true) && wear(map, false) == wear(off, false), "a start wears the clutch, once");
        auto rival = own;
        rival.pad82 = 0;
        if (parts.original) { career::BuildMenuRecord(t, rival, p = {}); Check(!p.reserved15E[16], "a rival's"); }
    }
    if (argc > 3) for (const bool rival : {false, true}) for (const char* id : {"nr34n", "h2s2n"}) Faults(argv[3], id, rival);
    if (argc > 3 && std::getenv("GT2_CAR_EXPANSION")) for (const bool rival : {false, true}) Faults(argv[3], "zse1n", rival); // a diesel, one of ours
    if (argc > 3) for (const char* id : {"nr34n", "h2s2n"}) Chassis(argv[3], id);
    if (argc > 3) Races(argv[3], "nr34n", 0), Races(argv[3], "n2rnn", 3), Races(argv[3], "h2s2n", 0);
    std::cout << "start and shift checks passed\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; } }
