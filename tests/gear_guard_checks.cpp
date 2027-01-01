// The money shift (tools/gt2game/gear_guard.h) and the kickdown of the automatic gearbox. argv[1] = a folder with carparam.
#include "../src/game/sim/physics_core.cpp" // its clutch and engine passes are internal
#include "../tools/gt2game/gear_guard.h"
#include "game/career/garage.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/car_info.h"
#include "gt2formats/semi_auto.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
using namespace gt2;
using gt2game::GearGuard;
static void Check(bool ok, const std::string& w) { if (!ok) throw std::runtime_error(w); }
constexpr int kStep = 0x10000 / 30;

struct Road { // one car, straight on, its wheels never spin
    std::unique_ptr<sim::CarBody> body = std::make_unique<sim::CarBody>();
    std::unique_ptr<sim::DriveStepWork> work = std::make_unique<sim::DriveStepWork>();
    sim::PhysicsContext context{}; sim::DrivetrainGlobals globals{}; double speed = 0; // m/s
    int limit = 0;
    explicit Road(sim::CarParams p, bool manual) {
        std::memset(static_cast<void*>(body.get()), 0, sizeof *body), std::memset(static_cast<void*>(work.get()), 0, sizeof *work);
        sim::SetupEngine(*body, p, 0);
        static const uint8_t table[48] = {};
        sim::SetupConstants constants;
        constants.gearAutoTable = table, constants.diffTypeCodes = reinterpret_cast<const int8_t*>(table);
        sim::SetupDrivetrain(*body, p, false, constants);
        body->driveType = 0, body->stepTime = kStep, body->clutchRequest = 0x1000, body->clutchState = 1, body->transmissionMode = manual, context.move.globals.rate = 30;
        for (auto& w : body->wheels) w.load = 4096;
        limit = body->revLimitRpm;
    }
    double Revs(int gear) const { return GearGuard::RevsAt(*body, gear); }
    void Put(int gear, double metres) { body->gear = uint8_t(gear), Roll(metres), body->engineSpeed = sim::EngineSpeedFromWheels(*body), sim::UpdateEngineRpm(*body); }
    void Roll(double metres) { speed = std::max(0.0, metres), body->forwardSpeed = int32_t(speed * 4096); // the axle that turns the engine as this speed does
        body->axleSpeed[1] = 1 << 16; const double per = double(sim::EngineSpeedFromWheels(*body)); const double want = Revs(body->gear) * 4096 / 60; body->axleSpeed[1] = per != 0 ? int32_t(65536.0 * want / per) : 0; }
};

// A driver brakes from the top of a gear down to second and pulls the lever every so often, or when the revs have fallen enough.
static double margin = GearGuard::kMargin;
struct Tally { int stops = 0, warned = 0, broke = 0; double worst = 0; };
static void Brake(const sim::CarParams& p, double g, int every, double from, double patience, Tally& t, bool brakes) {
    Road r(p, true);
    const int top = r.body->forwardGears;
    for (int start = 3; start <= top; start++) {
        r.body->gear = uint8_t(start);
        r.Roll(1); const double v = from * r.limit / r.Revs(start); r.Put(start, v);
        GearGuard guard; bool warned = false, broke = false;
        r.body->brake = brakes ? 4096 : 0, r.body->missedGear = 0;
        int since = every; // the first pull as the brakes go on
        for (int step = 0; step < 900 && r.speed > 4 && r.body->gear > 2; step++) {
            LogicalPad pad;
            since++;
            if (since >= every && (patience <= 0 || r.Revs(r.body->gear) < patience * r.limit)) since = 0;
            if (since < 3) pad.buttons |= kPadShiftDown; // a tenth of a second on the button
            const auto what = guard.Step(pad, *r.body, {r.limit, margin, false, true, true});
            warned |= what == GearGuard::What::kWarned, broke |= what == GearGuard::What::kForced;
            sim::GearRequest request{};
            request.shift = pad.buttons & kPadShiftDown ? -1 : 0;
            sim::UpdateGear(*r.body, request);
            t.worst = std::max(t.worst, r.Revs(r.body->gear) / r.limit);
            r.Roll(r.speed - g * 9.81 / 30);
        }
        t.stops++, t.warned += warned, t.broke += broke;
    }
}

// Full throttle from a low speed in the top gear; the shifts on the way.
static int Kick(const sim::CarParams& p, bool kick, double& seconds, int& lowest, double& revs) {
    Road r(p, false);
    const auto& e = *reinterpret_cast<const sim::EngineBlock*>(reinterpret_cast<const uint8_t*>(r.body.get()) + sim::kEngineBlockOffset);
    const int top = r.body->forwardGears;
    r.body->kickdown = kick, r.body->gear = uint8_t(top), r.Roll(1);
    r.Put(top, 22 > .5 * r.limit / r.Revs(top) ? .5 * r.limit / r.Revs(top) : 22);
    const double goal = r.speed + 10;
    int shifts = 0, out = 0; seconds = 0, lowest = top, revs = 0;
    for (; seconds < 40 && r.speed < goal; seconds += 1 / 30.) {
        r.body->throttle = r.body->effectiveThrottle = 0x1000;
        const int before = r.body->gear;
        sim::UpdateGear(*r.body, {});
        if (r.body->gear != before) { shifts++; if (std::getenv("KICK")) std::printf("%.2f %.1f m/s %d>%d %d rpm > %.0f up %d\n", seconds, r.speed, before, int(r.body->gear), int(r.body->engineRpm), r.Revs(r.body->gear), int(r.body->upshiftRpm)); if (r.body->gear < before) revs = std::max(revs, r.Revs(r.body->gear) / r.limit); }
        lowest = std::min<int>(lowest, r.body->gear);
        const double rev = r.Revs(r.body->gear);
        const double ratio = rev / 60 * 2 * 3.14159265 / std::max(r.speed, 1.0); // engine radians a metre
        double force = sim::Interpolate(e.xs, e.ys, e.count, int32_t(rev * 4096 / 60)) / 4. * ratio;
        if (r.body->clutchState != 1) { force = 0; if (++out > 6) out = 0, r.body->clutchState = 1; } // a fifth of a second a shift
        r.body->engineRpm = decltype(r.body->engineRpm)(rev);
        r.Roll(r.speed + (force * .85 / 1400 - r.speed * r.speed * .0003) / 30);
    }
    return shifts;
}

int main(int argc, char** argv) { try {
    Check(argc > 1, "the folder of carparam");
    if (argc > 3) margin = std::atof(argv[3]);
    std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    { // the rule itself
        sim::CarParams p{};
        auto c = *CatalogueCarConfig(t, PackCarId("zbc3n"));
        career::BuildMenuRecord(t, c, p);
        const auto pull = [](GearGuard& g, Road& r, GearGuard::Car c, int rest) { LogicalPad pad; pad.buttons = kPadShiftDown; const auto w = g.Step(pad, *r.body, c); const bool through = pad.buttons & kPadShiftDown;
            for (int i = 0; i < 3; i++) { LogicalPad held; held.buttons = kPadShiftDown; g.Step(held, *r.body, c); Check(through || !(held.buttons & kPadShiftDown), "a held lever asks once"); }
            for (int i = 0; i < rest; i++) { LogicalPad none; g.Step(none, *r.body, c); } return std::pair(w, through); };
        using W = GearGuard::What;
        Road r(p, true); r.body->gear = 4, r.Roll(1); r.Put(4, r.limit * .97 / r.Revs(4));
        r.body->brake = 0;
        const GearGuard::Car own{r.limit, GearGuard::kMargin, false, true, true}, smg{r.limit, GearGuard::kMargin, true, true, true}, lent{r.limit, GearGuard::kMargin, false, true, false}, arcade{r.limit, GearGuard::kMargin, false, false, false};
        Check(r.Revs(3) > r.limit * GearGuard::kMargin, "the test shift is a money shift");
        { GearGuard g; for (int round = 0; round < 2; round++, g.Reset()) { // a new race starts again
            Check(pull(g, r, own, 20) == std::pair(W::kWarned, false) && g.Saved() == 1, "the first is saved"); Check(pull(g, r, own, 900) == std::pair(W::kWarned, false) && g.Saved() == 2, "the second is saved");
            Check(pull(g, r, own, 20) == std::pair(W::kForced, true), "the third goes in, half a minute later too"); Check(g.Gear() == 3, "into third"); Check(pull(g, r, own, 20).first == W::kForced, "no more favours this race"); } }
        { GearGuard g; r.body->brake = 4096; for (int i = 0; i < 40; i++) Check(pull(g, r, own, 14 + i) == std::pair(W::kRefused, false), "early on the brakes costs nothing"); Check(g.Saved() == 0, "and is not counted"); r.body->brake = 0; }
        { Road s(p, true); s.body->gear = 4, s.Roll(1); s.Put(4, s.limit * 3.2 / s.Revs(3)); s.body->brake = 4096; GearGuard g; for (int i = 0; i < 9; i++) Check(pull(g, s, own, 14) == std::pair(W::kWarned, false) && g.Saved() == 1, "far too low on the brakes, tapping: one"); pull(g, s, own, 50), pull(g, s, own, 50); Check(pull(g, s, own, 50).first == W::kForced, "and in the end it breaks"); }
        { GearGuard g; pull(g, r, own, 3); for (int i = 0; i < 2; i++) Check(pull(g, r, own, 3) == std::pair(W::kWarned, false) && g.Saved() == 1, "a double tap is one pull"); Check(pull(g, r, own, 3).first == W::kWarned && g.Saved() == 2, "and the next one is not"); }
        { GearGuard g; for (int i = 0; i < 9; i++) Check(pull(g, r, smg, 20) == std::pair(W::kRefused, false), "the computer never lets it"); }
        { GearGuard g; for (int i = 0; i < 9; i++) Check(pull(g, r, lent, 20) == std::pair(W::kWarned, false) && !g.Saved(), "a lent car"); }
        { GearGuard g; Check(pull(g, r, arcade, 20) == std::pair(W::kNothing, true), "no garage, no rule"); }
        { GearGuard g; r.body->transmissionMode = 0; Check(pull(g, r, own, 20) == std::pair(W::kNothing, true), "an automatic"); r.body->transmissionMode = 1; }
        { Road s(p, true); s.body->gear = 4, s.Roll(1); s.Put(4, s.limit * 1.2 / s.Revs(3)); GearGuard g; for (int i = 0; i < 3; i++) Check(pull(g, s, own, 20) == std::pair(W::kNothing, true), "a little over is free"); GearGuard h; Check(pull(h, s, smg, 20).first == W::kRefused, "not for the computer"); }
        { // reverse on the move never goes in, and the second time it costs
            const auto press = [&](GearGuard& g, Road& s, GearGuard::Car c, int hold, int rest, bool wheel = false) { W w = W::kNothing; bool through = false;
                for (int i = 0; i < hold; i++) { LogicalPad pad; if (wheel) pad.wheel = true, pad.wheelGear = 2; else pad.buttons = kPadReverse; const W now = g.Step(pad, *s.body, c); if (now != W::kNothing) Check(w == W::kNothing, "one press, one grind"), w = now; through |= wheel ? pad.wheelGear == 2 : (pad.buttons & kPadReverse) != 0; }
                for (int i = 0; i < rest; i++) { LogicalPad none; if (wheel) none.wheel = true, none.wheelGear = uint8_t(s.body->gear + 2); g.Step(none, *s.body, c); } return std::pair(w, through); };
            for (const bool wheel : {false, true}) {
                GearGuard g; Check(press(g, r, own, 9, 12, wheel) == std::pair(W::kReverseWarned, false), "R: a warning"); Check(press(g, r, own, 9, 20, wheel) == std::pair(W::kReverseBroke, false), "R: half the gearbox");
                Check(press(g, r, own, 9, 100, wheel).first == W::kReverseWarned, "R: a warning again"); Check(press(g, r, own, 9, 20, wheel).first == W::kReverseWarned, "R: forgotten after three seconds");
                GearGuard h; for (int i = 0; i < 9; i++) Check(press(h, r, smg, 9, 12, wheel) == std::pair(W::kRefused, false), "R: the computer never lets it"); for (int i = 0; i < 9; i++) Check(press(h, r, lent, 9, 101, wheel).first == W::kReverseWarned, "R: a lent car");
                Check(press(h, r, arcade, 9, 20, wheel) == std::pair(W::kNothing, true), "R: no garage, no rule");
                r.body->transmissionMode = 0; Check(press(h, r, own, 9, 20, wheel) == std::pair(W::kRefused, false), "R: an automatic"); r.body->transmissionMode = 1;
                Road s(p, true); s.body->gear = 2, s.Roll(5.4); GearGuard k; for (int i = 0; i < 4; i++) Check(press(k, s, own, 9, 9, wheel) == std::pair(W::kNothing, true), "R: slow is as ever");
                s.Roll(5.7); Check(press(k, s, own, 9, 9, wheel).first == W::kReverseWarned, "R: 20 km/h");
                GearGuard b; r.body->brake = 4096; for (int i = 0; i < 9; i++) Check(press(b, r, own, 4, 20, wheel).first == W::kReverseWarned, "R: on the brakes, tapping"); r.body->brake = 0;
            }
        }
        { // an H-pattern
            GearGuard g; const auto at = [&](int gate, int steps) { W w = W::kNothing; int seen = 0; for (int i = 0; i < steps; i++) { LogicalPad pad; pad.wheel = true, pad.wheelGear = uint8_t(gate); const W now = g.Step(pad, *r.body, own); if (now != W::kNothing) w = now; seen = pad.wheelGear; } return std::pair(w, seen); };
            at(6, 5), at(1, 3);
            Check(at(5, 30) == std::pair(W::kWarned, 6), "the gate is shut, fourth stays"); Check(at(1, 5).first == W::kNothing, "neutral");
            at(6, 20), Check(at(5, 3) == std::pair(W::kWarned, 6), "a second push"); at(6, 20), Check(at(5, 1) == std::pair(W::kForced, 5), "a third push");
        }
    }
    const char* few[] = {"zbc3n", "zbm5n", "z0515", "z0494", "z0082", "z0205", "zvg1n", "zbdbn", "z0345", "z0440"};
    const char* names[] = {"330Ci", "M5 E39", "S2000", "Skyline R34", "Supra", "RX-7 FD", "Golf I GTI", "320d", "AE86", "Corvette C5"};
    struct Style { const char* name; double g; int every; double from, patience; bool brakes; };
    const Style styles[] = {{"race braking 1.0 g, a pull every 0.25 s", 1.0, 8, .97, 0, true}, {"race braking 1.0 g, every 0.4 s", 1.0, 12, .97, 0, true}, {"race braking 1.0 g, every 0.6 s", 1.0, 18, .97, 0, true}, {"braking 0.7 g, every 0.5 s", .7, 15, .97, 0, true}, {"braking 0.7 g, every 0.8 s", .7, 24, .97, 0, true}, {"race braking 1.0 g, every 1.1 s", 1.0, 33, .97, 0, true}, {"braking 0.7 g, every 1.1 s", .7, 33, .97, 0, true}, {"gentle braking 0.4 g, every 1.1 s", .4, 33, .97, 0, true},
                            {"a shift each time the revs fall to 80%, 0.7 g", .7, 9, .97, .8, true}, {"engine braking 0.2 g, a shift at 70% revs", .2, 9, .97, .7, false}, {"engine braking 0.2 g, a shift at 80% revs", .2, 9, .97, .8, false}, {"engine braking 0.2 g, a shift at 90% revs", .2, 9, .97, .9, false}, {"engine braking 0.2 g, blindly every second", .2, 30, .97, 0, false}};
    std::vector<uint32_t> all;
    { // the car decides who changes the gears: as sold an automatic does, with a gearbox of the shop its driver
        int automatics = 0, asSold = 0, swaps = 0, few = 0;
        for (uint32_t i = 0; i < CarCatalogueCount(t); i++) {
            const uint32_t id = CarCatalogueAt(t, i).spec.carId;
            const auto config = CatalogueCarConfig(t, id);
            if (!config || ListedGearbox(id) != Gearbox::kAutomatic) continue;
            automatics++, asSold += t.RowAs<GearboxRow>(kTableGearbox, config->gearbox).stage == 0;
            for (size_t r = 0; r < t.RowCount(kTableGearbox); r++) if (const auto& g = t.RowAs<GearboxRow>(kTableGearbox, r); g.carId == id && g.stage) { swaps++; if (t.RowAs<GearboxRow>(kTableGearbox, config->gearbox).gearCount < 3) { std::printf("fewer than 3 gears, and a gearbox in the shop: %s, %d gears\n", UnpackCarId(id).c_str(), g.gearCount); few++; } break; }
        }
        std::printf("automatics: %d, %d of them sold as one, %d with a gearbox in the shop, %d of these with fewer than 3 gears\n", automatics, asSold, swaps, few);
        Check(automatics > 20 && asSold == automatics, "an automatic is one when it is new");
        Check(!ShiftsByHand(PackCarId("z1031"), 4, false) && ShiftsByHand(PackCarId("z1031"), 6, true), "an automatic, and with another gearbox");
        Check(ShiftsByHand(PackCarId("z0812"), 6, false) && ShiftsByHand(PackCarId("t2s4n"), 5, false) && !ShiftsByHand(PackCarId("t2s4n"), 2, false), "paddles and levers are the driver's");
    }
    if (argc > 2) { std::ifstream names(argv[2], std::ios::binary); const CarInfo info(std::vector<uint8_t>{std::istreambuf_iterator<char>(names), {}}); for (size_t i = 0; i < info.Count(); i++) if (!WithdrawnCar(info.PackedIdAt(i)) && !SemiAutomatic(info.PackedIdAt(i))) {
        auto c = CatalogueCarConfig(t, info.PackedIdAt(i)); if (!c) continue; sim::CarParams p{}; career::BuildMenuRecord(t, *c, p);
        const Road r(p, true); bool whole = r.body->forwardGears > 2; for (int g = 1; g <= r.body->forwardGears; g++) whole &= r.body->revsPerSpeed[g] > 0; // a racing gearbox takes its ratios from a table of the disc
        if (whole) all.push_back(info.PackedIdAt(i)); } std::printf("%zu cars\n", all.size()); }
    for (const Style& s : styles) {
        Tally sum; std::string line;
        for (size_t i = 0; i < std::size(few); i++) { auto c = CatalogueCarConfig(t, PackCarId(few[i])); if (!c) continue; sim::CarParams p{}; career::BuildMenuRecord(t, *c, p); Tally one; Brake(p, s.g, s.every, s.from, s.patience, one, s.brakes); line += std::string("  ") + names[i] + " " + std::to_string(one.warned) + "/" + std::to_string(one.broke) + " of " + std::to_string(one.stops); }
        for (const uint32_t id : all) { auto c = CatalogueCarConfig(t, id); if (!c) continue; sim::CarParams p{}; career::BuildMenuRecord(t, *c, p); Brake(p, s.g, s.every, s.from, s.patience, sum, s.brakes); }
        Check(!s.brakes || (!sum.broke && sum.warned * 50 < std::max(1, sum.stops) * 1), std::string("braking is punished: ") + s.name + " " + std::to_string(sum.warned));
        std::printf("%s: all cars %d stops, %d warned, %d broke, at most %.2f of the limit\n %s\n", s.name, sum.stops, sum.warned, sum.broke, sum.worst, line.c_str());
    }
    { // the kickdown
        int cars = 0, kicked = 0, slower = 0; double with = 0, without = 0, high = 0;
        for (const uint32_t id : all) {
            auto c = CatalogueCarConfig(t, id); if (!c) continue;
            sim::CarParams p{}; career::BuildMenuRecord(t, *c, p);
            if (Road(p, false).body->forwardGears < 3) continue;
            double a = 0, b = 0, ra = 0, rb = 0; int la = 0, lb = 0;
            Kick(p, false, a, la, ra); const int n = Kick(p, true, b, lb, rb);
            if (cars < 8) std::printf("kickdown %s: %.1f s down to gear %d without, %.1f s down to gear %d with, %d shifts\n", UnpackCarId(id).c_str(), a, la, b, lb, n);
            cars++, kicked += lb < la, slower += b > a + .3, with += b, without += a, high = std::max(high, rb);
            Check(rb < 1, "a kickdown over the limit: " + UnpackCarId(id)); Check(n <= 8, "it hunts: " + UnpackCarId(id));
        }
        std::printf("kickdown: %d cars, %d change down further, %d are slower for it, 36 km/h more in %.1f s instead of %.1f s, revs after it up to %.2f of the limit\n", cars, kicked, slower, cars ? with / cars : 0, cars ? without / cars : 0, high);
    }
    std::cout << "gear guard checks passed\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; } }
