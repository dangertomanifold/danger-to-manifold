#include "used_lot.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>

#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"

namespace gt2game {
using namespace gt2;

std::vector<uint32_t> DiscCarsOf(const MenuPages::Dealer& dealer, const career::CareerData& data, const MenuPages& pages) {
    std::vector<uint32_t> cars = dealer.cars;
    if (dealer.disc < 0) return cars;
    std::set<uint32_t> others; // the catalogue also holds the cars of the expansion
    for (const auto& s : pages.ShowroomCars()) others.insert(s.id);
    for (uint32_t i = 0; i < CarCatalogueCount(data.tables); i++) {
        const auto row = CarCatalogueAt(data.tables, i);
        const uint32_t id = row.spec.carId;
        constexpr int kOpel = 24, kVauxhall = 35; // the American map has no Vauxhall dealer
        if ((row.maker != dealer.disc && !(dealer.disc == kOpel && row.maker == kVauxhall)) || (row.raceCar && !(dealer.special && UnlockedCar(id))) || others.contains(id) || WithdrawnCar(id)) continue;
        const auto* info = data.cars.Find(id);
        if (!info || !info->AvailableIn(kLanguageUsa) || info->name.find_first_not_of(' ') == std::string::npos) continue; // the hidden Polo has no name here
        if (CatalogueCarConfig(data.tables, id) && std::find(cars.begin(), cars.end(), id) == cars.end()) cars.push_back(id);
    }
    return cars;
}

UsedOffer UsedOfferOf(uint32_t car, int price, int used, uint32_t day) {
    std::mt19937 random(car * 2654435761u ^ day / kUsedLotDays * 40503u);
    random.discard(8);
    const double roll = random() / 4294967296.0; // the same everywhere, unlike the library's distributions
    const uint32_t paint = random();
    const double here = random() / 4294967296.0, driven = random() / 4294967296.0;
    const double missed = random() / 4294967296.0, what = random() / 4294967296.0;
    const double bad = missed < .2 ? .4 + 1.5 * missed : .1 * missed;
    const int km = 14000 + int(driven * 46000 / 500) * 500;
    return {here < .6, km, .03 + .09 * driven, what < .5 ? bad : 0, what < .5 ? 0 : bad, std::max(10, int(std::lround(std::min(used * (.85 + .3 * roll), price * .95) / 10) * 10)), paint};
}

} // namespace gt2game
