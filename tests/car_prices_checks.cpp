// The cars' prices in dollars (gt2formats/car_prices.h): argv[1] = the pack's assets folder, argv[2] = a disc image for the used
// cars of the Japanese dealers.
#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_prices.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/gt_menu_list.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
using namespace gt2;
using namespace gt2::career;
static void Check(bool ok, const std::string& w) { if (!ok) throw std::runtime_error(w); }

int main(int argc, char** argv) try {
    Check(argc > 1, "assets folder");
    int cars = 0;
    std::unique_ptr<CarParamTables> tables;
    for (const std::string loc : {"eng", "usa"}) {
        std::ifstream f(std::string(argv[1]) + "/carparam/" + loc + "_gtmode_data.dat.gz", std::ios::binary);
        Check(bool(f), "no tables");
        tables = std::make_unique<CarParamTables>(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
        const CarParamTables& t = *tables;
        for (size_t i = 0; i < CarCatalogueCount(t); i++) {
            const auto row = CarCatalogueAt(t, i);
            const uint32_t id = row.spec.carId;
            const std::string name = UnpackCarId(id);
            if (!row.price) continue;
            const auto p = prices::OfCar(id);
            if (!p && loc == "eng") continue; // three Nissans the European disc alone has: at the tables' prices
            Check(p.has_value(), name + " has no price: add it to car_prices.inc");
            Check(p->used >= 300 && p->used < p->fresh && p->fresh <= 5000000, name + ": " + std::to_string(p->fresh) + " new, " + std::to_string(p->used) + " used");
            Check(CataloguePrice(t, id) == p->fresh && ClassPrice(t, id) == int(row.price), name + ": the class of the car for its parts is the tables' price");
            gt2::career::GarageCar car{};
            car.carId = id;
            for (const int paid : {0, p->fresh, p->used, p->used / 2, int(row.price)}) {
                car.value = paid;
                wear::Put(car.config, {});
                const int good = SalePrice(t, car);
                wear::Put(car.config, {1, 1, 1, 1});
                const int worn = SalePrice(t, car);
                Check(good > 0 && worn > 0 && worn <= good && good <= p->used * .7 && (!paid || good <= paid * .9), name + " is sold at a profit");
            }
            cars++;
        }
    }
    int offers = 0;
    if (argc > 2) {
        DiscImage disc(argv[2]);
        GtfsVolume vol(disc);
        const auto lots = UsedCarLists::Load(vol);
        const auto info = CarInfoDirectory::Load(vol);
        int cheapest = 1 << 30;
        for (uint32_t day = 0; day < 600; day += 10)
            for (size_t maker = 0; maker < kUsedCarMakerCount; maker++) {
                const auto was = MenuUsedCarRows(lots, info, day, uint8_t(maker)), now = MenuUsedCarRows(lots, info, day, uint8_t(maker), kLanguageUsa, tables.get());
                Check(was.size() == now.size(), "used cars of a dealer");
                for (size_t i = 0; i < now.size(); i++, offers++) {
                    const auto p = prices::OfCar(now[i].carId);
                    Check(p && now[i].carId == was[i].carId && int(now[i].price) >= p->used * .79 && int(now[i].price) < p->fresh, "a used " + UnpackCarId(now[i].carId) + " at " + std::to_string(now[i].price));
                    cheapest = std::min(cheapest, int(now[i].price));
                }
            }
        std::cout << offers << " used cars on the disc's lists, from $" << cheapest << "\n";
    }
    std::cout << "ok: " << cars << " cars with real prices\n";
} catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
