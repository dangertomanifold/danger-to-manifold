// The temperatures of the tyres (game/sim/tyre_heat.h): what warms and cools them, what they cost, and what must not notice them.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "game/sim/race_sim.h"
#include "game/sim/street_physics.h"
#include "game/sim/tyre_heat.h"
#include "gt2formats/replay_card.h"
#include "game/sim/simulation_mode.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/drift_parts.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"
#include "race_options.h"

using namespace gt2;
using namespace gt2game;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}

sim::CarBody Body(int grip) {
    sim::CarBody b{};
    b.stepTime = 65536 / 30, b.tyreRubber = sim::heat::RubberOf(grip);
    b.sprungWeightPerAxle[0] = b.sprungWeightPerAxle[1] = 2 * 4096;
    for (auto& w : b.wheels) w.load = 5500; // the outside ones
    sim::heat::Start(b);
    return b;
}
// `slide` metres a second sideways at `speed`, on the limit of the grip, for so many seconds.
void Roll(sim::CarBody& b, double speed, double slide, double seconds) {
    sim::CarScratch block{};
    for (uint32_t w = 0; w < 4; w++) {
        block.wheels[w].steerCos = 4096;
        b.wheels[w].contactForwardSpeed = b.wheels[w].rimSpeed = int32_t(speed * 4096), b.wheels[w].contactLateralSpeed = int32_t(slide * 4096);
        b.wheels[w].lateralForce = slide > 0 ? 6000 : 0;
    }
    for (int k = 0; k < seconds * 30; k++) sim::heat::Step(b, block);
}

struct Run { std::vector<int32_t> own, rivals; double hottest = 0; uint8_t rivalRubber = 0; };
Run Race(const RaceData& data, bool heat, uint8_t mode, bool street, bool slides) {
    RaceData d = data;
    d.constants.tyreHeat = heat, d.constants.gameMode = mode;
    sim::RaceSim race;
    RaceOptions options;
    options.countdown = false;
    SetupRace(race, d, 4, options);
    race.SetStreetPhysics(street);
    Run r;
    for (int k = 0; k < 30 * 40; k++) {
        sim::PadRecord pad{};
        pad.flags = 7, pad.throttle = 4096;
        pad.steer = int16_t(slides && k > 200 ? (k / 90 % 2 ? 4000 : -4000) : 0);
        race.Step(&pad);
        const auto keep = [](std::vector<int32_t>& to, const sim::CarBody& b) { to.insert(to.end(), {b.position[0], b.position[1], b.forwardSpeed, b.lateralSpeed, b.yawRate}); };
        keep(r.own, race.CarAt(0).body);
        for (size_t i = 1; i < 4; i++) keep(r.rivals, race.CarAt(i).body), r.rivalRubber |= race.CarAt(i).body.tyreRubber;
        for (uint32_t w = 0; w < 4; w++) r.hottest = std::max(r.hottest, sim::heat::Degrees(race.CarAt(0).body, w));
    }
    return r;
}
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) return std::printf("usage: gt2tyreheatchecks <disc>\n"), 2;
    using namespace sim::heat;
    for (const auto& [grip, name] : {std::pair{100, "road tyres"}, std::pair{175, "the softest slicks"}}) {
        std::printf("%s: %.0f..%.0f C\n", name, Low(Body(grip)), High(Body(grip)));
        auto b = Body(grip);
        Check(Grip(b, 0, false) > .98 && Grip(b, 0, false) < 1, "  a race starts with nearly all of the grip");
        Roll(b, 35, 2.5, 60);
        Check(Level(b, 0) == 0 && Grip(b, 0, false) == 1, "  a quick lap keeps them at their best: " + std::to_string(int(Degrees(b, 0))) + " C");
        Roll(b, 17, 14, 5);
        const double five = Degrees(b, 2);
        Roll(b, 17, 14, 15);
        std::printf("  a slide: %.0f C after 5 s, %.0f after 20\n", five, Degrees(b, 2));
        Check(Level(b, 2) > .25 && Grip(b, 2, false) < .97 && Grip(b, 2, false) >= .85 && WearFaster(b, 2) > 1.4, "  a long slide overheats them, they grip less and wear faster");
        Roll(b, 25, 0, 25);
        Check(Level(b, 2) <= 0, "  25 s of rolling cool them: " + std::to_string(int(Degrees(b, 2))) + " C");
        Roll(b, 0, 0, 200);
        Check(Grip(b, 2, false) < .97 && Grip(b, 2, true) == 1, "  cold ones grip less, once, not twice in a race with wear of its own");
        for (int t = 0; t < 200; t++) { b.tyreHeat[0] = uint16_t(t * 128); if (Grip(b, 0, false) > 1) Check(false, "  never more grip than the original"); }
    }
    Check(1 - Grip([] { auto b = Body(175); b.tyreHeat[0] = 25 * 128; return b; }(), 0, false) > 1.5 * (1 - Grip([] { auto b = Body(100); b.tyreHeat[0] = 25 * 128; return b; }(), 0, false)), "cold slicks lose more than cold road tyres");

    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    { // the bit in the native trailer of a replay; every older file has it clear
        ReplayPayload p;
        p.race[0xA] = 2;
        p.players.push_back({std::vector<uint8_t>(0x1C0), std::vector<uint8_t>(0xFC), std::vector<uint8_t>(0x19)});
        const auto old = UnpackReplayPayload(PackReplayPayload(p));
        p.tyreHeat = true;
        const auto now = UnpackReplayPayload(PackReplayPayload(p));
        Check(!old.tyreHeat && now.tyreHeat && now.yellowFlags == p.yellowFlags && now.tyreWearScale == 0, "a replay keeps whether it was on, older ones run without");
    }
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    RaceData data;
    LoadRaceTrack(disc, vol, "test_in2", options, data);
    Check(data.constants.tyreHeat, "on in a race of GT Mode");
    for (const char* id : {"gbc8n", "iipun", "k2z2n", "gbc8n"}) AddCarRecord(vol, tables, PackCarId(id), CatalogueCarConfig(tables, PackCarId(id)).value(), 0, data);
    for (const bool street : {false, true}) {
        const std::string name = street ? "Street: " : "GT2: ";
        const Run off = Race(data, false, 2, street, true), on = Race(data, true, 2, street, true), again = Race(data, true, 2, street, true);
        Check(off.hottest == 0 && on.hottest > 60 && on.own != off.own, name + "the player's tyres warm up and it is felt, " + std::to_string(int(on.hottest)) + " C");
        Check(on.own == again.own && on.rivals == again.rivals, name + "the same input drives the same race again");
        Check(on.rivalRubber == 0, name + "the rivals' tyres have no temperature");
    }
    {
        const auto wait = [&](bool heat) { // the player stands still; what the rivals do must be the same to the bit
            RaceData d = data;
            d.constants.tyreHeat = heat, d.gridSlots = {3, 0, 1, 2}; // behind them, or they push him
            sim::RaceSim race;
            RaceOptions o;
            o.countdown = false;
            SetupRace(race, d, 4, o);
            std::vector<int32_t> trace;
            for (int k = 0; k < 30 * 60; k++) {
                sim::PadRecord pad{};
                pad.flags = 7;
                race.Step(&pad);
                for (size_t i = 1; i < 4; i++) trace.insert(trace.end(), {race.CarAt(i).body.position[0], race.CarAt(i).body.position[1], race.CarAt(i).body.forwardSpeed});
            }
            return trace;
        };
        Check(wait(true) == wait(false), "a minute of the rivals is the same with it on and off");
    }
    for (const uint8_t mode : {uint8_t(3), uint8_t(6), uint8_t(0), uint8_t(11)}) {
        sim::ShellState other;
        other.gameMode = mode;
        DataOptions o;
        o.shell = &other;
        RaceData d;
        LoadRaceTrack(disc, vol, "test_in2", o, d);
        Check(!d.constants.tyreHeat, "off in game mode " + std::to_string(mode));
    }
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL %s\n", e.what());
    return 1;
}
