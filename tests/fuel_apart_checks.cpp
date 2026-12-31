// The pump and the injectors sold apart from the turbo kits, on every kit of the tables. A car that has its big turbo from before keeps its fuel, its
// power and its map; one that gets it now is held back by the stock injectors until the Fuel department has sold it bigger ones.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"

using namespace gt2;

namespace {
void Check(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
}
} // namespace

int main(int count, char** args) try {
    Check(count > 1, "fuel_apart_checks <assets>");
    std::ifstream file(std::string(args[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(file), {}});
    const auto power = [&](CarConfig c, const dyno::Map* map) {
        sim::CarParams record{};
        uint8_t out[0x200]{};
        const dyno::Preview driven(map, 1);
        career::BuildMenuRecord(t, c, record), career::CarPowerFigures(record, out);
        return out[0] | out[1] << 8;
    };
    std::vector<double> lost[5];
    int small = 0, weaker = 0, kits = 0, untouched = 0;
    for (uint32_t k = 0; k < t.RowCount(kTableTurboKit); k++) {
        const auto& kit = t.RowAs<TurboKitRow>(kTableTurboKit, k);
        if (!kit.stage || !kit.carId || kit.carId & 0x80000000) continue;
        const auto sold = CatalogueCarConfig(t, kit.carId);
        if (!sold) continue;
        const std::string name = UnpackCarId(kit.carId) + " turbo " + std::to_string(kit.stage);
        CarConfig before = *sold;
        before.turboKit = uint16_t(k);
        before.pad82 = dyno::Tunable(kit.carId) ? 0 : dyno::kNoMap;
        for (uint32_t i = 0; i < t.RowCount(kTableComputer); i++)
            if (const auto& ecu = t.RowAs<PowerPartRow>(kTableComputer, i); ecu.carId == kit.carId && ecu.byte08) before.computer = uint16_t(i);
        const auto was = DynoPartsOf(t, before);
        Check(was.fuel == (kit.stage >= 2) && !was.ShortOfFuel(), name + ": the old kit came without fuel");
        // Our own car: the garage gives it what its kit had, and nothing it can feel changes.
        career::GarageCar car{};
        car.carId = kit.carId, car.config = before;
        career::MarkFuelApart(car, t);
        const auto is = DynoPartsOf(t, car.config);
        Check(is == was && is.Key() == was.Key() && fuel::FuelApart(car.config) && fuel::Fitted(car.config, fuel::kFuel) == (kit.stage >= 2), name + ": the garage changed the car");
        const auto once = car.config;
        career::MarkFuelApart(car, t);
        Check(!std::memcmp(&once, &car.config, sizeof(once)), name + ": marked twice");
        // Bought now, on a marked car.
        CarConfig bare = before;
        fuel::MarkFuelApart(bare);
        const auto dry = DynoPartsOf(t, bare);
        Check(dry.fuel == 0 && dry.ShortOfFuel() == (kit.stage >= 2), name + ": a new kit brings fuel");
        kits++;
        if (kit.stage < 2) continue;
        Check(dry.Key() != was.Key(), name + ": the same map for less fuel");
        const auto &full = dyno::BestMap(was, 0), &best = dyno::BestMap(dry, 0);
        const auto base = dyno::BaseMap(dry, 0);
        double most = 0, baseDuty = 0;
        for (int z = 0; z < dyno::kZones; z++) {
            const double rpm = was.ZoneRpm(z);
            most = std::max(most, dyno::Read(dry, best, rpm, 1).injectorDuty), baseDuty = std::max(baseDuty, dyno::Read(dry, base, rpm, 1).injectorDuty);
        }
        Check(most <= 1.04 && baseDuty <= 1.04, name + ": the safe maps ask for too much fuel " + std::to_string(baseDuty));
        const int fed = power(once, &full), held = power(bare, &best), forced = power(bare, &full);
        Check(power(before, &full) == fed, name + ": the power of an old car changed");
        Check(held <= fed + 1 && forced <= fed + 1, name + ": no power lost without fuel: " + std::to_string(fed) + " " + std::to_string(held) + " " + std::to_string(forced));
        const double loss = 1 - double(held) / fed;
        if (kit.stage == 2) { // against the turbo below it, mapped
            CarConfig one = bare;
            for (uint32_t i = 0; i < t.RowCount(kTableTurboKit); i++)
                if (const auto& r = t.RowAs<TurboKitRow>(kTableTurboKit, i); r.carId == kit.carId && r.stage == 1) one.turboKit = uint16_t(i);
            if (one.turboKit != bare.turboKit) small++, weaker += held < power(one, &dyno::BestMap(DynoPartsOf(t, one), 0));
        }
        untouched += loss < .02, lost[kit.stage].push_back(loss);
        if (std::string("zse1n zvgdn zbddn zbn3n zpa6n zia4n zbc3n nr34n h2irn m2g6n t2srn z0653").find(UnpackCarId(kit.carId)) != std::string::npos)
            std::printf("  %s: %d with the fuel, %d mapped without, %d on the full map without\n", name.c_str(), fed, held, forced);
    }
    for (int s = 2; s <= 4; s++) {
        auto& v = lost[s];
        std::sort(v.begin(), v.end());
        std::printf("turbo %d on stock injectors: %.0f %% less power (%.0f to %.0f, %zu cars)\n", s, 100 * v[v.size() / 2], 100 * v.front(), 100 * v.back(), v.size());
    }
    std::printf("turbo 2 on stock injectors weaker than turbo 1: %d of %d\n", weaker, small);
    // A big turbo in the garage, a small one on the car: the injectors are bought, not fitted. A set of its own stays.
    career::GarageCar car{};
    car.config = *CatalogueCarConfig(t, PackCarId("zse1n")), car.carId = PackCarId("zse1n");
    fuel::Fit(car.config, fuel::kFuel, 2);
    career::MarkFuelApart(car, t);
    Check(fuel::Fitted(car.config, fuel::kFuel) == 2 && !fuel::Owned(car.config, fuel::kFuel, 1), "a set of its own");
    // Maps saved with the small set next to a big kit still count.
    dyno::Parts p;
    p.turboStage = 3, p.boostCap10 = 15, p.fuel = 1;
    Check(dyno::SameParts(p.Key(), p) && dyno::SameParts(p.Key() | 1u << 20, p) && !dyno::SameParts(p.Key() | 2u << 20, p), "old maps");
    p.fuel = 0;
    Check(!dyno::SameParts((p.Key() & ~(3u << 20)) | 1u << 20, p), "a map for more fuel");
    CarConfig rival{};
    rival.flags = 1, rival.torqueMultiplier100 = 100;
    fuel::MarkFuelApart(rival);
    Check(rival.torqueMultiplier100 == 100 && !fuel::FuelApart(rival), "a rival marked");
    std::printf("fuel apart: %d kits passed, %d lose under 2 %%\n", kits, untouched);
} catch (const std::exception& e) {
    std::printf("FAILED: %s\n", e.what());
    return 1;
}
