// Cars without ABS (gt2formats/abs_parts.h): who has them, the kit, and how the wheels lock.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "game/career/tuning.h"
#include "game/sim/aid_lamps.h"
#include "game/sim/race_sim.h"
#include "game/sim/simulation_mode.h"
#include "gt2formats/abs_parts.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/replay_card.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "lock_watch.h"
#include "race_common.h"

using namespace gt2;
using namespace gt2game;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}
struct Stop { double metres = 0, seconds = 0; double locked[2] = {}, slip = 0, turned = 0, regained = 0; std::vector<int32_t> trace; };
// Full throttle up to `from`, then the pedal as asked; `steer` while braking.
template <class Pedal> Stop Brake(const RaceData& data, bool lockUps, bool street, bool button, double from, int steer, Pedal pedal, bool switchedOff = false) {
    RaceData d = data;
    d.constants.lockUps = lockUps, d.constants.tyreHeat = false;
    sim::RaceSim race;
    RaceOptions options;
    options.countdown = false;
    SetupRace(race, d, 1, options);
    race.SetStreetPhysics(street);
    if (switchedOff) {
        sim::EngineTrim t;
        t.torque.fill(0x1000), t.absOff = true;
        race.TrimEngine(0, t);
    }
    Stop s;
    bool on = false;
    int frames = 0;
    double turned = 0;
    for (int k = 0; k < 30 * 90; k++) {
        const auto& b = race.CarAt(0).body;
        const double v = b.forwardSpeed / 4096.;
        if (!on && v * 3.6 >= from) on = true;
        sim::PadRecord pad{};
        pad.flags = button ? 3 : 7;
        if (on) pad.brake = uint16_t(button ? 1 : std::lround(pedal(frames / 30.) * 4096)), pad.steer = int16_t(steer);
        else pad.throttle = 4096;
        race.Step(&pad);
        if (!on) continue;
        frames++;
        s.metres += v / 30;
        for (uint32_t w = 0; w < 4; w++) if (v > 5 && b.wheels[w].rimSpeed < b.forwardSpeed / 5) s.locked[w / 2] += .5 / 30;
        if (frames > 1.6 * 30 && v > 5 && b.wheels[0].rimSpeed < b.forwardSpeed / 2) s.regained += 1 / 30.;
        if (v > 5) s.slip = std::max(s.slip, 1 - b.wheels[0].rimSpeed / double(b.forwardSpeed));
        s.trace.insert(s.trace.end(), {b.position[0], b.position[1], b.forwardSpeed, b.yawRate});
        turned += b.yawRate / 128. * 360 / 4096 / 30, s.turned = std::max(s.turned, std::abs(turned));
        if (v < 1) break;
    }
    s.seconds = frames / 30.;
    return s;
}
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) return std::printf("usage: gt2abschecks <disc>\n"), 2;
    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    for (const char* id : {"tlvon", "ioeln", "h2ben", "uscon", "s222n", "dvpgn", "ns14n", "vcs6n"}) Check(!abs::Factory(PackCarId(id)), std::string("without: ") + id);
    for (const char* id : {"nr34n", "gb28n", "hnsxn", "h2crn", "s2i5n", "mlnnn", "ccrcn"}) Check(abs::Factory(PackCarId(id)), std::string("with: ") + id);

    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    RaceData data;
    LoadRaceTrack(disc, vol, "test_in2", options, data);
    Check(data.constants.lockUps, "on in a race of GT Mode");
    for (const uint8_t mode : {uint8_t(3), uint8_t(6), uint8_t(0), uint8_t(11)}) {
        sim::ShellState other;
        other.gameMode = mode;
        DataOptions o;
        o.shell = &other;
        RaceData d;
        LoadRaceTrack(disc, vol, "test_in2", o, d);
        Check(!d.constants.lockUps, "off in game mode " + std::to_string(mode));
    }
    ReplayPayload p;
    p.race[0xA] = 2;
    p.players.push_back({std::vector<uint8_t>(0x1C0), std::vector<uint8_t>(0xFC), std::vector<uint8_t>(0x19)});
    const auto old = UnpackReplayPayload(PackReplayPayload(p));
    p.lockUps = true;
    const auto now = UnpackReplayPayload(PackReplayPayload(p));
    Check(!old.lockUps && now.lockUps && now.tyreHeat == p.tyreHeat && now.yellowFlags == p.yellowFlags, "a replay keeps it, older ones run without");

    const auto with = [&](const char* id, bool kit) {
        RaceData d = data;
        auto config = CatalogueCarConfig(tables, PackCarId(id)).value();
        const int level = abs::Level(config);
        if (kit) abs::FitKit(config, true), Check(abs::KitFitted(config) && abs::Level(config) == level, "  the kit keeps the level of the traction control");
        AddCarRecord(vol, tables, PackCarId(id), config, 0, d);
        return d;
    };
    const auto full = [](double) { return 1.; };
    for (const char* id : {"tlvon", "ioeln", "ns14n", "uscon", "h2ben", "vcs6n", "nr34n"}) {
        const RaceData d = with(id, false);
        const bool none = !abs::Factory(PackCarId(id));
        for (const bool street : {false, true}) {
            const double v = std::string(id) == "h2ben" ? 100 : 120;
            const auto held = [&](double share) { return Brake(d, true, street, false, v, 0, [share](double) { return share; }); };
            const Stop abs = Brake(d, false, street, false, v, 0, full), lock = held(1);
            std::printf("%s %s from %.0f: with ABS %.1f m (slip %.2f)", id, street ? "Street" : "GT2", v, abs.metres, abs.slip);
            for (double share : {.5, .8, .88, .92, .96, 1.}) {
                const Stop s = held(share);
                std::printf(" | %.0f%% %.1f m lock %.1f/%.1f s slip %.2f", share * 100, s.metres, s.locked[0], s.locked[1], s.slip);
            }
            std::printf("\n");
            if (!none) { Check(abs.trace == lock.trace, "  a car with ABS drives exactly as before"); continue; }
            Check(held(.84).trace == Brake(d, false, street, false, v, 0, [](double) { return .84; }).trace, "  below the end of the pedal exactly as before");
            Check(lock.locked[0] > .5, "  the front wheels lock with the pedal on the floor");
            Check(lock.locked[1] <= lock.locked[0], "  the rear ones not before them");
            Check(lock.metres > abs.metres * 1.005 && lock.metres < abs.metres * 1.25, "  the stop is longer, but not hopeless");
            Check(lock.turned < 8, "  the car stays straight");
            const Stop eased = Brake(d, true, street, false, v, 0, [](double t) { return t < 1.6 ? 1 : .8; });
            Check(eased.locked[0] < lock.locked[0] && eased.regained < .35, "  a little less pedal gives the wheels back (in " + std::to_string(eased.regained) + " s)");
            const Stop key = Brake(d, true, street, true, v, 0, full);
            Check(key.locked[0] + key.locked[1] < .2 && key.metres < abs.metres * 1.15, "  a button does not lock them: " + std::to_string(key.metres) + " m");
            const Stop bend = Brake(d, true, street, false, v, 3000, full), bendAbs = Brake(d, false, street, false, v, 3000, full);
            std::printf("      steering: %.0f degrees with ABS, %.0f without\n", bendAbs.turned, bend.turned);
            const Stop kit = Brake(with(id, true), true, street, false, v, 0, full);
            Check(kit.trace == abs.trace, "  the kit stops it exactly as the ABS of before");
        }
    }
    { // three lock-ups, then the grass
        const auto drive = [](int locks, bool hasAbs, int roll, bool grass) {
            auto b = std::make_unique<sim::CarBody>();
            LockWatch watch;
            b->lockUps = !hasAbs, b->forwardSpeed = 30 * 4096;
            int told = 0;
            const auto run = [&](int steps, int brake, int rim, int surface) {
                b->brake = int16_t(brake);
                for (auto& w : b->wheels) w.rimSpeed = rim, w.surface = uint8_t(surface);
                for (int i = 0; i < steps; i++) told += watch.Step(*b);
            };
            for (int i = 0; i < locks; i++) run(20, 0x1000, 0, 0), run(roll, 0, 30 * 4096, 0);
            run(60, 0, 30 * 4096, grass ? 3 : 0);
            return told;
        };
        Check(drive(3, false, 30, true) == 1, "three lock-ups and the grass: once");
        Check(drive(2, false, 30, true) == 0 && drive(3, false, 30, false) == 0 && drive(3, true, 30, true) == 0, "not with two, not on the road, not with ABS");
        Check(drive(3, false, 200, true) == 0, "not when the grass comes much later");
    }
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    // The lamps of the three systems, and each of them switched off at the wheel.
    struct Lamps { int abs = 0, tcs = 0, esp = 0, locked = 0, flashes = 0; std::vector<int32_t> trace; };
    const auto aids = [&](const RaceData& d, bool street, double from, int brake, int steer, bool sideways, const std::vector<sim::EngineTrim>& trims) {
        sim::RaceSim race;
        RaceOptions options;
        options.countdown = false;
        RaceData copy = d;
        copy.constants.tyreHeat = false;
        SetupRace(race, copy, 1, options);
        race.SetStreetPhysics(street);
        for (const auto& t : trims) race.TrimEngine(0, t);
        Lamps l;
        sim::AidLamp lamp;
        bool on = false, lit = false;
        for (int k = 0; k < (sideways || brake ? 900 : 200); k++) { // a straight of seven seconds
            const auto& b = race.CarAt(0).body;
            on |= b.forwardSpeed / 4096. * 3.6 >= from;
            sim::PadRecord pad{};
            pad.flags = 7, pad.throttle = uint16_t(on && brake ? 0 : 4096), pad.brake = uint16_t(on ? brake : 0), pad.steer = int16_t(on ? steer : 0);
            if (on && sideways) pad.throttle = 4096, pad.steer = int16_t(k / 20 % 2 ? 4096 : -4096); // thrown from side to side
            race.Step(&pad);
            l.abs += sim::AbsWorks(b), l.tcs += sim::TcsWorks(b), l.esp += sim::EspWorks(b);
            if (on && brake && b.forwardSpeed > 5 * 4096 && b.wheels[0].rimSpeed < b.forwardSpeed / 5) l.locked++;
            lamp.Step(sim::AbsWorks(b) || sim::TcsWorks(b));
            l.flashes += lamp.Lit() && !lit, lit = lamp.Lit();
            l.trace.insert(l.trace.end(), {b.position[0], b.position[1], b.forwardSpeed, b.yawRate});
            if (on && brake && b.forwardSpeed < 4096) break;
        }
        return l;
    };
    sim::EngineTrim on, noAbs, noEsp, noTcs;
    on.torque.fill(0x1000), noAbs = noEsp = noTcs = on, noAbs.absOff = noEsp.espOff = true, noTcs.tcsFalloff10 = 0;
    // Every car of the sweep locks its front wheels with the ABS switched off, and stays drivable.
    for (const char* id : {"nr34n", "gb28n", "hnsxn", "h2crn", "s2i5n", "mlnnn", "ccrcn"}) for (const bool street : {false, true}) {
        const RaceData d = with(id, false);
        const Stop on = Brake(d, true, street, false, 120, 0, full), off = Brake(d, true, street, false, 120, 0, full, true);
        Check(off.locked[0] > .5 && off.locked[1] <= off.locked[0] && off.metres < on.metres * 1.4, std::string("ABS switched off: ") + id + " " + std::to_string(on.metres) + " m, " + std::to_string(off.metres) + " without");
    }
    for (const bool street : {false, true}) {
        const std::string in = street ? " (Danger to Manifold)" : " (GT2)";
        const RaceData has = with("nr34n", false), not_ = with("ns14n", false);
        const Lamps soft = aids(has, street, 100, 1200, 0, false, {}), hard = aids(has, street, 100, 4096, 0, false, {}), off = aids(has, street, 100, 4096, 0, false, {noAbs});
        std::printf("lamps%s: ABS soft %d steps, hard %d in %d flashes; switched off %d, locked %d\n", in.c_str(), soft.abs, hard.abs, hard.flashes, off.abs, off.locked);
        Check(soft.abs <= 3 && hard.abs > 15 && hard.flashes >= 3, "  ABS works under hard braking only" + in);
        Check(!off.abs && off.locked > 5 && !hard.locked, "  switched off the wheels lock" + in);
        Check(aids(has, street, 100, 4096, 0, false, {noAbs, on}).trace == hard.trace, "  on again as before" + in);
        Check(aids(not_, street, 100, 4096, 0, false, {}).abs == 0, "  never in a car without it" + in);
        RaceData part = data;
        const uint32_t id = PackCarId("n2rnn");
        auto config = CatalogueCarConfig(tables, id).value();
        if (const int row = career::PartRow(tables, 0x26, id); row >= 0) config.tractionControl = uint16_t(row);
        if (const int row = career::PartRow(tables, 0, id); row >= 0) config.activeStability = uint16_t(row);
        AddCarRecord(vol, tables, id, config, 0, part);
        sim::EngineTrim tcs = on;
        tcs.torque.fill(0x3000), noTcs.torque.fill(0x3000), tcs.tcsFalloff10 = TcsFalloffGains(tables, config).back(); // enough for the wheels to spin
        Check(part.params[0].tcsGain10 && part.params[0].asmYawGain100, "  the parts of the shop are in");
        const Lamps start = aids(part, street, 400, 0, 0, false, {tcs}), startOff = aids(part, street, 400, 0, 0, false, {noTcs});
        const Lamps slide = aids(part, street, 90, 0, 0, true, {}), slideOff = aids(part, street, 90, 0, 0, true, {noEsp});
        if (std::getenv("AIDS")) for (int steer : {500, 1000, 1500, 2000, 3000, 4096}) {
            const Lamps bend = aids(part, street, 80, 0, steer, false, {});
            std::printf("       held at %d: esp %d of 200\n", steer, bend.esp);
        }
        std::printf("       TCS flat out %d steps, off %d; ESP thrown about %d, straight %d, off %d\n", start.tcs, startOff.tcs, slide.esp, start.esp, slideOff.esp);
        Check(start.tcs > 0 && !startOff.tcs && start.trace != startOff.trace, "  the traction control" + in);
        Check(slide.esp > 0 && !start.esp && !slideOff.esp && slide.trace != slideOff.trace, "  the stability control" + in);
        Check(aids(part, street, 90, 0, 0, true, {noEsp, on}).trace == slide.trace, "  on again as before" + in);
    }
    using L = sim::AidLamps;
    Check(L::Shown({}, false, true) == 0 && L::Shown({}, true, true) == 2 && L::Shown({}, true, false) == 0, "no lamp without the system, a steady one when it is off");
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL %s\n", e.what());
    return 1;
}
