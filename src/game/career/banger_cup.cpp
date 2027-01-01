#include "game/career/banger_cup.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "game/career/car_history.h"
#include "game/career/results.h"
#include "game/career/tuning.h"
#include "gt2formats/shift_lockout.h"
#include "gt2formats/abs_parts.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_prices.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/drift_parts.h"
#include "gt2formats/engine_extras.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/gtmode_tables.h"

namespace gt2::career::banger {
namespace {
constexpr int kMapPrice = 10;    // as in Backyard Mods; the distributor and the screw cost nothing
constexpr double kHolds = .85;   // a part worn tyre with more tread gone than this does not pass
constexpr int kTyrePart = 0x27;  // back onto the road tyres' rims

std::optional<CarConfig> Plain(const CarParamTables& t, uint32_t id) { // as a car of the garage: no rival's marks, or nothing can be done to it
    auto c = CatalogueCarConfig(t, id);
    if (c) c->flags &= uint8_t(~1), c->pad82 = dyno::kNoMap;
    return c;
}
bool TyresPass(const CarParamTables& t, const GarageCar& car) {
    const auto worn = history::ChassisOf(car);
    return worn.old && ChassisKitOf(t, car).tyres == 0 && std::max(worn.front, worn.rear) <= kHolds;
}
} // namespace

int PowerOf(const CarParamTables& t, const CarConfig& config) {
    CarConfig c = config;
    sim::CarParams record{};
    BuildMenuRecord(t, c, record);
    uint8_t figures[0x200]{};
    CarPowerFigures(record, figures);
    return figures[0] | figures[1] << 8;
}

int ValueOf(const CarParamTables& t, uint32_t id) {
    const auto row = FindCatalogueRow(t, id);
    return row ? prices::Used(id, int(CarCatalogueAt(t, *row).price)) : 0;
}

bool Eligible(const CarParamTables& t, uint32_t id) {
    const int value = ValueOf(t, id);
    if (value <= 0 || value > kMostValue || ForgottenCar(id) || !backyard::Beater(t, id)) return false;
    const auto c = Plain(t, id);
    return c && MustHave(t, *c) >= 0;
}

int MustHave(const CarParamTables& t, const CarConfig& c) {
    const uint32_t sold = backyard::Sold(t, c);
    for (const int mod : {backyard::kMap, backyard::kTiming, backyard::kFuelScrew})
        if (sold & backyard::Bit(mod)) return mod;
    return -1;
}

int GroupOf(const CarParamTables& t, uint32_t id) {
    const auto c = Plain(t, id);
    return c && PowerOf(t, *c) > kBorder ? 1 : 0;
}

bool FromShop(const CarParamTables& t, uint32_t id, const CarConfig& c) {
    const auto stock = CatalogueCarConfig(t, id);
    if (!stock) return true;
    for (const auto row : {&CarConfig::brakes, &CarConfig::drivetrain, &CarConfig::gearbox, &CarConfig::suspension, &CarConfig::lsd, &CarConfig::lightweight, &CarConfig::racingModify, &CarConfig::portPolish,
                           &CarConfig::engineBalance, &CarConfig::displacement, &CarConfig::computer, &CarConfig::naTune, &CarConfig::turboKit, &CarConfig::flywheel, &CarConfig::clutch, &CarConfig::propellerShaft,
                           &CarConfig::muffler, &CarConfig::intercooler, &CarConfig::activeStability, &CarConfig::tractionControl})
        if (c.*row != (*stock).*row) return true;
    return fuel::Fitted(c, fuel::kFuel) || fuel::Fitted(c, fuel::kIgnition) || fuel::ControllerFitted(c) || extras::AllFitted(c) || drift::HydroFitted(c) || drift::Fitted(c.byte7B, drift::kWelded) ||
           drift::Fitted(c.byte7B, drift::kAngleKit) || (c.tcsLevel & abs::kFitted) || lockout::Fitted(c);
}

std::vector<Need> Check(const CarParamTables& t, const GarageCar& car) {
    const uint32_t id = car.carId;
    const int mod = MustHave(t, car.config);
    std::vector<Need> out = {{Need::kValue, Eligible(t, id)}, {Need::kShop, !FromShop(t, id, car.config)}};
    if (wear::NoStart(wear::Of(car.config))) out.push_back({Need::kEngine, false});
    out.push_back({Need::kTyres, TyresPass(t, car), kPartWornPrice});
    if (mod >= 0) out.push_back({Need::kMod, (backyard::Fitted(t, car.config) & backyard::Bit(mod)) != 0, mod == backyard::kMap ? kMapPrice : 0, mod});
    return out;
}

bool FitTheLot(GarageBlock& garage, int slot, const CareerData& data, int day) {
    GarageCar& car = GarageCarAt(garage, slot);
    const auto needs = Check(data.tables, car);
    int bill = 0;
    for (const Need& n : needs) {
        if (!n.ok && n.what != Need::kTyres && n.what != Need::kMod) return false;
        bill += n.ok ? 0 : n.price;
    }
    if (bill > int64_t(garage.money)) return false;
    garage.money -= bill;
    for (const Need& n : needs) {
        if (n.ok) continue;
        std::vector<uint8_t> scratch(0x400, 0);
        if (n.what == Need::kTyres) {
            RemovePart(garage, slot, kTyrePart, data, BuildScratch{scratch.data()});
            auto worn = history::ChassisOf(car);
            worn.front = .5, worn.rear = .6, worn.old = true; // as the Backyard Mods sell them
            history::KeepChassis(car, worn, day);
        } else {
            backyard::Fit(data.tables, car.config, n.mod, true);
            auto sheet = std::make_unique<TuneSheet>(); // the figures of the garage follow
            LoadCarSheet(*sheet, car, data.tables);
            StoreCarSheet(car, *sheet, data.tables, BuildScratch{scratch.data()});
        }
    }
    return true;
}

std::vector<Rival> Rivals(const CarParamTables& t, const CarInfoDirectory& cars, int group, uint32_t own, int power, size_t count, uint32_t seed) {
    std::vector<Rival> all;
    std::vector<std::string> names{[&] { const auto* i = cars.Find(own); return i ? i->name : std::string(); }()};
    for (size_t row = 0; row < CarCatalogueCount(t); row++) {
        const uint32_t id = CarCatalogueAt(t, row).spec.carId;
        const auto* info = cars.Find(id);
        if (!info || id == own || !Eligible(t, id) || GroupOf(t, id) != group) continue;
        auto config = Plain(t, id);
        backyard::Fit(t, *config, MustHave(t, *config), true);
        all.push_back({id, *config, 0});
    }
    for (size_t i = all.size(); i > 1; i--) std::swap(all[i - 1], all[NextRandom(seed) % i]);
    for (auto& r : all) { // another mod on every other car
        if (NextRandom(seed) % 2) {
            static constexpr int kMore[] = {backyard::kSilencer, backyard::kSprings, backyard::kInterior, backyard::kCat, backyard::kCone, backyard::kLid, backyard::kAirbox, backyard::kCherry};
            const int mod = kMore[NextRandom(seed) % std::size(kMore)];
            if (backyard::Sold(t, r.config) & backyard::Bit(mod)) backyard::Fit(t, r.config, mod, true);
        }
        r.power = PowerOf(t, r.config);
    }
    const auto apart = [&](const Rival& r) { return std::abs(std::log(double(std::max(r.power, 1)) / std::max(power, 1))); };
    std::ranges::stable_sort(all, {}, apart);
    std::vector<Rival> out;
    const size_t near = std::max<size_t>(count + 3, size_t(std::ranges::count_if(all, [&](const Rival& r) { return apart(r) < .25; }))); // about a quarter more or less, or the nearest there are
    all.resize(std::min(all.size(), near));
    for (size_t i = all.size(); i > 1; i--) std::swap(all[i - 1], all[NextRandom(seed) % i]);
    for (const bool twice : {false, true}) // the same model in two model years only when nothing else is left
        for (const auto& r : all) {
            if (out.size() >= count) break;
            const std::string& name = cars.Find(r.id)->name;
            const std::string model = name.substr(0, name.rfind('\''));
            const bool known = std::ranges::any_of(names, [&](const std::string& n) { return n.starts_with(model); });
            if (known != twice || std::ranges::find(out, r.id, &Rival::id) != out.end()) continue;
            names.push_back(name), out.push_back(r);
        }
    return out;
}
} // namespace gt2::career::banger
