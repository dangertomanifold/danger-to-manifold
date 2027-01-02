// The automatic ratios keep their hands off the wear and the car's number in its history (car_wear.h, car_history.h), and a car whose wear
// they overwrote up to 1.8 is mended when the garage is loaded.
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "game/career/car_history.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"

using namespace gt2;
using namespace gt2::career;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    if (!ok) std::printf("FAIL  %s\n", what.c_str());
    failed += !ok;
}
bool Same(const CarConfig& a, uint16_t c, uint16_t e, uint16_t o) { return a.word7C == c && a.word7E == e && a.word80 == o; }
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) return std::printf("gt2gearboxwearchecks <disc>\n"), 2;
    const DiscImage disc(argv[1]);
    const GtfsVolume vol(disc);
    const CareerData data = CareerData::Load(disc, vol);
    const CarParamTables& t = data.tables;
    int cars = 0, boxes = 0;
    std::vector<uint8_t> room(0x1000);
    const BuildScratch scratch{room.data()};
    auto g = std::make_unique<GarageBlock>();
    auto sheet = std::make_unique<TuneSheet>();
    std::set<uint32_t> ids; // every car with such a gearbox
    for (size_t i = 0; i < t.RowCount(kTableGearbox); i++)
        if (const auto& row = t.RowAs<GearboxRow>(kTableGearbox, i); row.gearAutoSet && data.cars.Find(row.carId)) ids.insert(row.carId);
    for (const uint32_t id : ids) {
        const std::string name = UnpackCarId(id);
        for (int kind : {13, 14, 15}) {
            g->count = 0, g->money = 10000000;
            if (BuyCar(*g, id, 0, 100, data, *sheet, scratch) != 1) break;
            cars += kind == 13;
            career::GarageCar& car = career::GarageCarAt(*g, 0);
            if (PartRow(t, kind, id) < 0 || PartPurchaseCheck(*g, 0, kind, t) != 1) continue;
            history::SetStore({}); // in memory
            history::Entry arrived;
            arrived.kind = history::Entry::kArrived, arrived.value = 100;
            car.config.word7E = 0;
            history::Add(car, arrived);
            const uint16_t number = car.config.word7E;
            wear::Put(car.config, {.oil = .6, .engine = .2, .turbo = .1, .clutch = .4});
            const uint16_t engine = car.config.word7C, oil = car.config.word80;
            BuyPart(*g, 0, kind, t);
            FitPartToCar(*g, 0, kind, 0, 0, data, scratch);
            const std::string what = name + " gearbox " + std::to_string(kind - 12);
            Check(Same(car.config, engine, number, oil), what + ": bought, the wear and the number stay");
            if (!t.RowAs<GearboxRow>(kTableGearbox, car.config.gearbox).gearAutoSet) continue;
            boxes++;
            LoadCarSheet(*sheet, car, t);
            int16_t out[8], lo[8], hi[8];
            for (int v : {10, 20, 30}) {
                SettingValue s[10]{};
                s[0].value = int16_t(v);
                SetSetting(*sheet, kSettingGearAuto, s, 1, data);
                const int n = SheetGearRanges(*sheet, data, out, lo, hi);
                for (int i = 0; i < n; i++) Check(lo[i] <= out[i] && out[i] <= hi[i], what + ": gear " + std::to_string(i + 1) + " is in its range at " + std::to_string(v));
            }
            StoreCarSheet(car, *sheet, t, scratch);
            Check(Same(car.config, engine, number, oil), what + ": set, the wear and the number stay");
            MarkGarageForDyno(*g, t);
            Check(Same(car.config, engine, number, oil), what + ": a sound car is left as it is");

            // As 1.8 left it.
            const auto spoil = [&] { car.config.word7C = uint16_t(car.config.finalDrive), car.config.word7E = 2, car.config.word80 = 2; };
            spoil();
            MarkGarageForDyno(*g, t);
            const wear::Wear w = wear::Of(car.config);
            Check(w.engine == 0 && w.turbo == 0 && w.oil == 0 && w.clutch == 0, what + ": the overwritten wear is gone");
            Check(car.config.word7E == number, what + ": the history is found again");
            Check(car.powerFlags != 0, what + ": it still has its power");
            spoil();
            car.config.word80 = 0x0305; // it has raced since
            MarkGarageForDyno(*g, t);
            Check(car.config.word80 == 0x0305 && car.config.word7C == uint16_t(car.config.finalDrive), what + ": a guess is not made");
        }
    }
    std::printf("%d cars, %d automatic gearboxes, %d failed\n", cars, boxes, failed);
    return failed || boxes < 100;
} catch (const std::exception& e) {
    std::printf("ERR %s\n", e.what());
    return 1;
}
