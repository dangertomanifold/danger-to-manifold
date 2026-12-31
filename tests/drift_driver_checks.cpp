// The B-Spec driver's drift show (tools/gt2game/drift_driver.h) on the real courses: <disc.raw2352>. A race against four AI
// cars is driven to the end, mostly sideways; played back from the recorded pad it is the same race.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "drift_driver.h"
#include "game/sim/street_physics.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"

using namespace gt2;
using namespace gt2game;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}
struct Run { bool finished = false; double seconds = 0, sideways = 0; int spins = 0; std::vector<ReplayFrame> pads; std::vector<int32_t> trace; };
Run Race(const RaceData& data, const std::array<uint16_t, 16>& pedals, const std::vector<ReplayFrame>* replay) {
    RaceOptions options;
    options.laps = 2;
    sim::RaceSim race;
    SetupRace(race, data, int(data.gridSlots.size()), options);
    const auto& body = race.CarAt(0).body;
    std::vector<sim::PadRecord> pads(race.CarCount());
    Run run;
    drift::Driver driver;
    if (!race.SetDriven(0, true, {}, drift::LooseRear(body))) return run;
    driver.Start(race, 0);
    bool round = false;
    int k = 0, slides = 0;
    for (; k < 30 * 600 && !body.finishFlag; k++) {
        const ReplayFrame frame = replay ? (*replay)[size_t(k)] : FrameOfPad(driver.Pad(race, pedals));
        if (!replay) run.pads.push_back(frame);
        pads[0] = PadOfFrame(frame, pedals);
        race.Step(pads.data());
        const double angle = std::abs(sim::street::DriftAngle(body)), speed = std::hypot(body.forwardSpeed / 4096., body.lateralSpeed / 4096.);
        slides += speed > 5 && angle > 10;
        run.spins += speed > 5 && angle > 90 && !round, round = speed > 5 && angle > 60;
        if (k % 30 == 0) for (size_t i = 0; i < race.CarCount(); i++) run.trace.push_back(race.CarAt(i).body.position[0]), run.trace.push_back(race.CarAt(i).body.position[1]);
        if (replay && size_t(k + 1) >= replay->size()) { k++; break; }
    }
    run.finished = body.finishFlag != 0, run.seconds = k / 30., run.sideways = double(slides) / k;
    return run;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    const auto pedals = PedalTable(disc);
    const auto load = [&](const char* course, const char* car, int rivals) {
        RaceData data;
        sim::ShellState shell;
        shell.gameMode = 2;
        DataOptions options;
        options.shell = &shell;
        LoadRaceTrack(disc, vol, course, options, data);
        data.gridSlots.clear();
        for (int i = 0; i <= rivals; i++) {
            const uint32_t id = PackCarId(i == 0 ? car : "n234n");
            AddCarRecord(vol, tables, id, *CatalogueCarConfig(tables, id), i == 0 ? 0 : 2, data);
            data.gridSlots.push_back(uint8_t(i));
        }
        return data;
    };
    const auto text = [](const char* format, auto... values) { char out[200]; std::snprintf(out, sizeof(out), format, values...); return std::string(out); };
    struct Case { const char *course, *car; double least; };
    for (const Case& c : {Case{"autumn", "hnsrn", .4}, Case{"laguna", "n234n", .28}, Case{"highway", "hnsrn", .32}, Case{"pikes", "n234n", .25}, Case{"autumn", "mgton", .3}}) {
        const RaceData data = load(c.course, c.car, 4);
        const Run run = Race(data, pedals, nullptr);
        Check(run.finished && run.sideways > c.least && run.spins <= 2, text("%s, %s: %.0f s, sideways %.0f %% of the time, %d spins", c.course, c.car, run.seconds, run.sideways * 100, run.spins));
        const Run again = Race(data, pedals, &run.pads);
        Check(run.trace == again.trace, "    its replay is the same race");
    }
    // What the show changes on the car, and that all of it goes back when the player takes over.
    {
        const RaceData data = load("autumn", "hnsrn", 0);
        RaceOptions options;
        options.countdown = false;
        sim::RaceSim race;
        SetupRace(race, data, 1, options);
        auto& body = race.CarAt(0).body;
        body.transmissionMode = 1, body.tcsGain = 777, body.tcsFalloffGain = 55;
        const sim::CarBody before = body;
        Check(!race.StreetPhysics() && race.SetDriven(0, true, {}, 120) && race.DriftShow(0) && body.transmissionMode == 0 && body.tcsFalloffGain == 0 && !race.CallToPits(0), "a drift show: automatic, no traction control, no pit call");
        Check(race.SetDriven(0, false, {}) && !race.Driven(0) && std::memcmp(&before, &body, sizeof(before)) == 0, "taking over: the car is the player's own again");
        Check(race.SetDriven(0, true, {}) && race.Driven(0) && !race.DriftShow(0) && body.controlClass == 2, "the ordinary B-Spec driver is the AI as before");
    }
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    return failed != 0;
}
