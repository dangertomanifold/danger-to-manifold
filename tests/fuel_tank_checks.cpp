// The fuel tank (game/career/fuel_tank.h): <assets> <folder for the pages> [disc.raw2352]. With the disc also the thirst of
// whole AI races and a car that runs dry.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "driver_choice.h"
#include "game/career/career_state.h"
#include "game/career/fuel_tank.h"
#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2export/png_writer.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"

using namespace gt2;
using namespace gt2game;
namespace tank = gt2::career::tank;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    if (!ok) std::printf("FAIL  %s\n", what.c_str());
    failed += !ok;
}
career::GarageCar Bought(const CarParamTables& t, uint32_t id) {
    career::GarageCar g{};
    g.carId = g.modelId = id, g.config = *CatalogueCarConfig(t, id);
    CarConfig config = g.config;
    sim::CarParams record{};
    career::BuildMenuRecord(t, config, record);
    uint8_t figures[0x200]{};
    career::CarPowerFigures(record, figures);
    g.powerFlags = uint16_t(figures[0] | figures[1] << 8);
    return g;
}
void Save(const std::string& path, const std::vector<uint32_t>& pixels) {
    std::vector<uint8_t> bytes(pixels.size() * 4);
    std::memcpy(bytes.data(), pixels.data(), bytes.size());
    WritePngRgba(path, 1280, 720, bytes);
}
void Races(const char* path) {
    DiscImage disc(path);
    GtfsVolume vol(disc);
    const auto t = CarParamTables::Load(vol);
    const char* const kCars[] = {"zse1n", "efesr", "zbc3n", "zft6n", "n234n", "h2lin"}; // two diesels, a petrol six, a 126p, a GT-R, a kei car
    double most = 0, least = 9;
    for (const char* course : {"autumn", "highway", "laguna"}) {
        RaceData d;
        sim::ShellState shell;
        shell.gameMode = 2;
        DataOptions o;
        o.shell = &shell;
        LoadRaceTrack(disc, vol, course, o, d);
        d.constants.catchUp = sim::CatchUpTuning{};
        std::vector<tank::Car> cars;
        for (const char* code : kCars) {
            const uint32_t id = PackCarId(code);
            cars.push_back(tank::Of(t, Bought(t, id)));
            AddCarRecord(vol, t, id, *CatalogueCarConfig(t, id), 0, d);
            d.gridSlots.push_back(uint8_t(d.gridSlots.size()));
        }
        const size_t n = cars.size();
        RaceOptions ro;
        ro.laps = 2, ro.aiPlayer = true, ro.countdown = false;
        sim::RaceSim race;
        SetupRace(race, d, n, ro);
        std::vector<sim::PadRecord> pads(n);
        std::vector<double> burnt(n);
        for (int step = 0; step < 30 * 900; step++) {
            race.Step(pads.data());
            bool all = true;
            for (size_t i = 0; i < n; i++)
                if (const auto& b = race.CarAt(i).body; b.finishFlag == 0) all = false, burnt[i] += tank::Burnt(b, false, cars[i].afr, cars[i].diesel, 1 / 30.0);
            if (all) break;
        }
        const double km = 2 * (d.extras.courseLength / 65536.0) / 1000;
        for (size_t i = 0; i < n; i++) {
            const double share = burnt[i] / tank::Need(cars[i], km);
            std::printf("%-8s %s %3.0f PS: %.1f l/100 km, %.0f%% of the estimate, tank %.0f l\n", course, kCars[i], cars[i].power, burnt[i] / km * 100, share * 100, cars[i].capacity);
            most = std::max(most, share), least = std::min(least, share);
        }
    }
    Check(most <= 1 && least > .5, "no race takes more than the estimate, and it is not far off");

    RaceData d; // out of fuel on the straight: the throttle does nothing, the car rolls to a stand and stays there
    LoadRaceTrack(disc, vol, "highway", {}, d);
    for (const char* code : kCars) {
        const uint32_t id = PackCarId(code);
        AddCarRecord(vol, t, id, *CatalogueCarConfig(t, id), 0, d);
        d.gridSlots.push_back(uint8_t(d.gridSlots.size()));
    }
    const size_t n = std::size(kCars);
    for (const bool driver : {true, false}) { // the B-Spec driver keeps his foot down, the player's throttle is shut
        RaceOptions ro;
        ro.laps = 9, ro.aiPlayer = true, ro.countdown = false;
        sim::RaceSim race;
        SetupRace(race, d, n, ro);
        std::vector<sim::PadRecord> pads(n);
        for (int step = 0; step < 450; step++) race.Step(pads.data());
        for (size_t i = 0; i < n; i++) {
            race.CutFuel(i);
            if (!driver) race.CarAt(i).body.controlClass = 0;
        }
        for (int step = 0; step < 30 * 60; step++) race.Step(pads.data());
        for (size_t i = 0; i < n; i++) {
            const auto& b = race.CarAt(i).body;
            const double kmh = b.forwardSpeed / 4096.0 * 3.6;
            std::printf("dry      %s: %.2f km/h after a minute, %d rpm, gear %d, %s, lap %d\n", kCars[i], kmh, int(b.engineRpm), int(b.gear), driver ? "driver" : "player", int(b.lap));
            Check(std::abs(kmh) < 1, std::string(kCars[i]) + " stands without fuel");
        }
    }
}
} // namespace

int main(int argc, char** argv) try {
    if (argc < 3) return 2;
    std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary), n(std::string(argv[1]) + "/.carinfoa", std::ios::binary);
    const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    const std::string out = argv[2];
    const size_t count = CarCatalogueCount(t);
    for (size_t row = 0; row < count; row++) {
        const uint32_t id = CarCatalogueAt(t, row).spec.carId;
        if (!CatalogueCarConfig(t, id)) continue;
        const double litres = tank::Capacity(t, id);
        Check(litres >= 22 && litres <= 100, "the tank of " + UnpackCarId(id));
    }
    auto car = Bought(t, PackCarId("zbc3n"));
    const auto fresh = tank::Of(t, car);
    Check(car.byteA1 == 0 && fresh.litres == fresh.capacity && fresh.capacity > 58 && fresh.capacity < 70, "a car of an older save has a full tank, the 330Ci's holds about 63 l");
    double last = fresh.capacity;
    for (double litres = fresh.capacity; litres >= 0; litres -= .1) {
        tank::Put(car, fresh.capacity, litres);
        const double kept = tank::Of(t, car).litres;
        Check(kept <= litres + 1e-6 && kept > litres - fresh.capacity / 250 - 1e-6 && kept <= last, "what is left stays in the tank");
        last = kept;
    }
    tank::Put(car, fresh.capacity, 0);
    Check(tank::Of(t, car).litres == 0, "empty is empty");
    tank::Put(car, fresh.capacity, fresh.capacity);
    Check(car.byteA1 == 0, "full is full");
    Check(tank::Need(fresh, 20) < fresh.capacity / 2 && tank::Need(fresh, 100) > tank::Need(fresh, 20), "a few laps are no matter for a full tank");
    Check(tank::Thirst(fresh, 20, false) == 1 && tank::Thirst(fresh, 900, true) == 1 && tank::Need(fresh, 900) * tank::Thirst(fresh, 900, false) < fresh.capacity, "a race without pit stops can always be finished on a full tank");
    Check(tank::Price(0) == 0 && tank::Price(37.2) == 38 && tank::PumpSeconds(0) == 0 && tank::PumpSeconds(41) == 11, "the pump");
    Save(out + "/fuel-ask.png", DrawFuel({"BMW 330Ci '00", 6.4, 63, 14.2, 5, 57, false}, true));
    Save(out + "/fuel-ask-pits.png", DrawFuel({"Nissan SKYLINE GT-R Vspec II (R34) '00", 31, 69, 132, 40, 38, true}, false));
    if (argc > 3) Races(argv[3]);
    std::printf(failed ? "fuel: %d failed\n" : "fuel tank checks passed\n", failed);
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL %s\n", e.what());
    return 1;
}
