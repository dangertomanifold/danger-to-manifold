#include "gt2formats/backyard_mods.h"
#include "gt2formats/engine_extras.h"

#include <algorithm>
#include <cmath>

#include "game/sim/car_setup.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_prices.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/gtmode_tables.h"

namespace gt2::backyard {
namespace {
// Resistor, fuel screw, tuning box and distributor share a bit: no engine has two of these. So do the lid and the airbox.
// The friend's map takes the first bit on a petrol engine, on a diesel the aquarium valve's, which no diesel gets.
uint8_t ExhaustBit(int mod, bool diesel) {
    switch (mod) {
    case kMap: return diesel ? 0x10 : 0x08;
    case kResistor: case kFuelScrew: case kBox: case kTiming: return 0x08;
    case kTee: return 0x10;
    case kFake: return diesel ? 0 : 0x10; // no turbo, no valve in its hose; a diesel's is kDieselSpeaker
    case kLid: case kAirbox: return 0x20;
    case kSilencer: return 0x40;
    case kSprings: return 0x80;
    default: return 0;
    }
}
// A diesel's map has the speaker's bit; the only one without a turbo is front-driven and leaves that of the bricks free.
constexpr uint16_t kDieselSpeaker = WordBit(kBricks);
constexpr uint8_t kInteriorFlag = 0x20;
// The diesels with an electronic distributor pump, the only ones the resistor fools: no common rail, no unit injectors.
bool ElectronicPump(uint32_t carId) {
    for (const char* id : {"zaa9n", "zse1n", "zvgsn", "zvl7n", "zaa3n", "zov2n"}) if (PackCarId(id) == carId) return true;
    return false;
}
bool CommonRail(uint32_t carId) { // a pressure sensor on the rail to lie about
    for (const char* id : {"zbdbn", "zbddn", "zbcdn", "zbcdr", "zbn3n", "zia4n", "zaj4n", "zph2n", "z0395", "zhd2n", "zff8n"}) if (PackCarId(id) == carId) return true;
    return false;
}
bool Older(const CarParamTables& t, uint32_t carId, int before) { // 96: no diagnostic socket for the dongle; 86: no exhaust gas recirculation, no catalyst (about)
    const auto row = FindCatalogueRow(t, carId);
    const int year = row ? CarCatalogueAt(t, *row).year : 0;
    return year >= 50 && year < before;
}
bool RearDriven(const CarParamTables& t, const CarConfig& c) { const int drive = t.RowAs<DrivetrainRow>(kTableDrivetrain, c.drivetrain).driveType; return drive != 1 && drive != 2; }
bool Has(uint32_t mods, int mod) { return mods & Bit(mod); }
} // namespace

bool AirCooled(uint32_t carId) { // no radiator, no switch
    for (const char* id : {"zft6n", "zft2n", "zvk1n", "z0786", "z0179", "iio5n", "z0027", "z0875", "z0876", "s236n", "z0936", "z0935", "z0131", "z0352", "z0127", "z1044",
                           "bu41n", "bu42n", "bub2n", "buc1n", "buc9n", "bucrn", "buctn", "buthn", "z0581", "z0601", "z0777"}) if (PackCarId(id) == carId) return true;
    return false;
}

bool Beater(const CarParamTables& t, uint32_t carId) {
    const auto at = FindCatalogueRow(t, carId);
    if (!at) return false;
    const auto row = CarCatalogueAt(t, *at);
    const int year = !row.year ? 0 : row.year >= 50 ? 1900 + row.year : 2000 + row.year;
    const int used = prices::Used(carId, int(row.price));
    if (row.raceCar || dyno::TunerBuilt(carId) || year > kNewestYear || used <= 0 || used > kMostPrice) return false;
    const auto config = CatalogueCarConfig(t, carId);
    return config && !DynoPartsOf(t, *config).openEcu;
}

uint32_t Sold(const CarParamTables& t, const CarConfig& c) {
    const uint32_t carId = t.RowAs<EngineRow>(kTableEngine, c.engine).carId;
    const auto stock = CatalogueCarConfig(t, carId);
    if (!stock) return 0;
    const auto p = DynoPartsOf(t, *stock);
    uint32_t out = Bit(kSilencer) | Bit(kSprings) | Bit(kInterior) | Bit(kMagnets) | Bit(kSticker) | Bit(kFan) | Bit(kCovers) | Bit(kDrilled) | Bit(kCherry);
    if (!p.Turbo() && !(p.diesel && RearDriven(t, *stock))) out |= Bit(kFake);
    if (!AirCooled(carId)) out |= Bit(kSwitch);
    if (RearDriven(t, *stock)) out |= Bit(kWeld) | Bit(kBricks);
    if (!p.carburettor && !p.pump && !Older(t, carId, 86)) out |= Bit(kEgr) | Bit(kCat);
    if (!p.carburettor && !p.pump) out |= Bit(kMap) | (Older(t, carId, 96) ? 0 : Bit(kNitro));
    if (p.diesel) out |= ElectronicPump(carId) ? Bit(kResistor) : p.pump ? Bit(kFuelScrew) : CommonRail(carId) ? Bit(kBox) : 0;
    else if (p.carburettor && !dyno::Injected(carId)) out |= Bit(kTiming);
    out |= p.carburettor && !dyno::Injected(carId) ? Bit(kLid) : Bit(kAirbox) | Bit(kCone);
    if (p.factoryTurbo && !p.carburettor && !p.pump) out |= Bit(kBoostScrew) | (p.diesel ? 0 : Bit(kTee));
    return out;
}

const char* NameOf(int mod) {
    static constexpr const char* kNames[kMods] = {"Resistor Mod", "Fuel Screw", "Timing by Ear", "Aquarium Valve", "Manual Boost Controller", "Flipped Air Cleaner Lid", "Drilled Airbox", "Cut Out the Silencer",
        "Cut Springs", "Rear Seats and Spare Out", "Stage 1 Map from a Friend", "Drilled Brake Discs", "Beer Can EGR Blank", "Gutted Catalyst", "Welded Diff, Dad's Welder", "Radiator Fan on a Switch",
        "Bricks in the Boot", "Cherry Bomb Backbox", "Chinese Cone Filter", "Cheap Tuning Box", "Fake Blow-Off Valve", "Fuel Line Magnets", "RACING Sticker", "NitroOBD2 Dongle", "Electric Turbo", "Big Red Caliper Covers"};
    return kNames[mod];
}

uint32_t Fitted(const CarParamTables& t, const CarConfig& c) {
    if (!Marked(c)) return 0;
    const uint32_t carId = t.RowAs<EngineRow>(kTableEngine, c.engine).carId;
    const bool diesel = dyno::Diesel(carId);
    uint32_t out = 0;
    for (int m = 0; m < kMods; m++)
        if (m == kBoostScrew ? ScrewFitted(c) : m == kInterior ? (c.flags & kInteriorFlag) != 0 : m == kWeld ? WeldMark(c) && Beater(t, carId) : m == kFake && diesel ? (c.steering & kDieselSpeaker) != 0 : WordBit(m) ? (c.steering & WordBit(m)) != 0 : (c.exhaustByte & ExhaustBit(m, diesel)) != 0) out |= Bit(m);
    return out & Sold(t, c);
}

uint32_t Active(const CarParamTables& t, const CarConfig& c, const dyno::Parts& p) {
    uint32_t out = Fitted(t, c);
    if (!out) return 0;
    const auto drop = [&](int mod, bool useless) { if (useless) out &= ~Bit(mod); };
    const bool ecu = !p.carburettor && (p.BoughtEcu() || (p.factoryEcu && c.pad82 != 0 && c.pad82 != dyno::kNoMap)); // it sees through every trick
    for (int m : {kResistor, kFuelScrew, kBox, kTee, kBoostScrew, kMap}) drop(m, ecu);
    drop(kTiming, c.pad82 != 0 && c.pad82 != dyno::kNoMap); // set on the dyno since
    const bool intake = p.cams || extras::Has(p, extras::kFilter); // a real one is in its place
    drop(kFake, p.Turbo()), drop(kLid, intake), drop(kAirbox, intake), drop(kSilencer, p.exhaust), drop(kCone, intake), drop(kCherry, p.exhaust), drop(kCat, p.exhaust);
    if (const auto stock = CatalogueCarConfig(t, t.RowAs<EngineRow>(kTableEngine, c.engine).carId))
        drop(kSprings, c.suspension != stock->suspension), drop(kInterior, c.lightweight != stock->lightweight), drop(kDrilled, c.brakes != stock->brakes), drop(kWeld, c.lsd != stock->lsd);
    return out;
}

void Fit(const CarParamTables& t, CarConfig& c, int mod, bool on) {
    if (!Ours(c)) return;
    const bool diesel = dyno::Diesel(t.RowAs<EngineRow>(kTableEngine, c.engine).carId);
    const uint8_t bit = ExhaustBit(mod, diesel);
    if (mod == kBoostScrew) FitScrew(c, on);
    else if (mod == kInterior) c.flags = uint8_t(on ? c.flags | kInteriorFlag : c.flags & ~kInteriorFlag);
    else if (mod == kWeld) { if (!(c.byte7B & drift::kWelded)) c.byte7B = uint8_t((c.byte7B & ~kWeldBits) | (on ? drift::kWelded << 1 : 0)); } // who has bought a real one uses that
    else if (const uint16_t word = mod == kFake && diesel ? kDieselSpeaker : WordBit(mod)) c.steering = uint16_t(on ? c.steering | word : c.steering & ~word);
    else c.exhaustByte = uint8_t(on ? c.exhaustByte | bit : c.exhaustByte & ~bit);
    if (const int rival = RivalOf(mod); on && rival >= 0 && !(rival == kTee && diesel)) Fit(t, c, rival, false); // a diesel's map has the valve's bit
}

int LuckOf(uint32_t carId) { return int((carId * 2654435761u >> 16) % 3); }

double Torque(const dyno::Parts& p, double revs) {
    const uint32_t m = p.backyard;
    const bool diesel = p.diesel;
    const int luck = p.luck;
    const double low = std::clamp(1 - revs, 0.0, 1.0), top = std::clamp(revs, 0.0, 1.0);
    double gain = 1;
    if (Has(m, kResistor)) gain *= 1.06;
    if (Has(m, kBox)) gain *= 1.08;
    if (Has(m, kFuelScrew)) gain *= 1.09 + .03 * low; // the smoke takes over at the top
    if (Has(m, kTiming)) gain *= luck == kGood ? 1.03 : luck == kPings ? 1.02 : .97;
    if (Has(m, kTee)) gain *= 1.06;
    // A diesel makes power from fuel: the air alone brings little, unless something else has added the fuel.
    if (Has(m, kBoostScrew)) gain *= !diesel ? 1.10 : m & (Bit(kResistor) | Bit(kFuelScrew) | Bit(kBox) | Bit(kMap)) ? 1.05 : 1.02;
    if (Has(m, kMap)) gain *= luck == kLate ? .97 : !p.Turbo() ? diesel ? 1.05 : 1.03 : diesel ? 1.18 : 1.12;
    if (Has(m, kAirbox)) gain *= 1 + .012 * top;
    if (Has(m, kSilencer)) gain *= 1 + .015 * top - .01 * low;
    if (Has(m, kEgr)) gain *= 1 + .015 * low;
    if (Has(m, kCat)) gain *= 1 + .025 * top;
    if (Has(m, kSwitch)) gain *= .99;
    if (Has(m, kCherry)) gain *= 1 + .004 * top;
    if (Has(m, kCone)) gain *= 1 - .05 * low; // hot air, and nothing at the top
    return gain;
}

Mixture MixtureOf(const dyno::Parts& p) {
    const uint32_t m = p.backyard;
    const bool diesel = p.diesel;
    const int luck = p.luck;
    Mixture out;
    if (Has(m, kResistor)) out.afr /= 1.08, out.heat += 20;
    if (Has(m, kBox)) out.afr /= 1.12, out.heat += 40;
    if (Has(m, kFuelScrew)) out.afr /= 1.18, out.heat += 60;
    if (Has(m, kTiming)) luck == kPings ? void(out.knock += 1.2) : luck == kLate ? void(out.heat += 40) : void();
    if (Has(m, kTee)) out.afr *= diesel ? 1.06 : 1.02, out.boost += .15, out.heat += 15, out.knock += .4;
    if (Has(m, kBoostScrew)) out.afr *= diesel ? 1.13 : 1.05, out.boost += .3, out.heat += diesel ? 10 : 35, out.knock += diesel ? 0 : 1.6;
    if (Has(m, kMap)) { // a diesel's smokes, a petrol engine's has the ignition of better fuel
        if (diesel) out.afr /= luck == kGood ? 1.12 : 1.22, out.heat += luck == kGood ? 30 : 70;
        else out.heat += 20, out.knock += luck == kPings ? 1.6 : luck == kGood ? .4 : 0, out.afr *= luck == kLate ? .9 : 1;
        if (p.Turbo()) out.boost += .15;
    }
    return out;
}

Strain StrainOf(const dyno::Parts& p) {
    const uint32_t m = p.backyard;
    Strain s;
    const auto on = [&](int mod, double engine, double turbo) { if (Has(m, mod)) s.engine *= engine, s.turbo *= turbo; };
    on(kResistor, 2, 1.6), on(kFuelScrew, 5, 3), on(kTiming, p.luck == kPings ? 4 : 1.5, 1), on(kTee, 2, 4), on(kBoostScrew, p.diesel ? 2 : 5, 6);
    on(kBox, 2, 1.6), s.injectors *= Has(m, kBox) ? 3 : 1;
    on(kLid, 1.3, 1), on(kAirbox, 1.4, 1.3); // dust
    on(kCone, 1.4, 1.3); // it filters nothing
    on(kSwitch, .9, 1);  // cooler
    on(kMap, p.luck == kGood ? 2.5 : 4, 3);
    return s;
}

void Apply(sim::CarParams& p, const dyno::Parts& parts) {
    const uint32_t m = parts.backyard;
    if (!m) return;
    const int count = std::min<int>(p.torquePointCount, 16);
    for (int i = 0; i < count; i++) {
        const double revs = p.revLimitRpm100 ? double(p.torqueRpm100[i]) / p.revLimitRpm100 : .5;
        p.torque[i] = uint16_t(std::clamp(std::lround(p.torque[i] * Torque(parts, revs)), 1L, 65535L));
    }
    if (Has(m, kInterior)) p.weightKg = int16_t(std::max(200, p.weightKg - kSeatsKg));
    if (Has(m, kBricks)) { // all of it on the rear axle
        const int kg = p.weightKg;
        p.weightKg = int16_t(kg + kBricksKg), p.frontWeightPercent = uint8_t(std::lround(double(p.frontWeightPercent) * kg / (kg + kBricksKg)));
    }
    if (Has(m, kWeld)) p.diffTypeCode[1] = 1; // as drift::Apply
    if (Has(m, kDrilled)) for (auto* brake : {&p.brakeFront, &p.brakeRear}) *brake = uint8_t(std::min(255L, std::lround(*brake * 1.04)));
    if (Has(m, kSprings))
        for (int axle = 0; axle < 2; axle++) {
            p.rideHeightMm[axle] = uint8_t(std::max(50, p.rideHeightMm[axle] - kCutMm));
            p.suspension[axle][0] = uint8_t(std::min(255, p.suspension[axle][0] * 13 / 10)); // fewer coils are stiffer, on dampers that stayed soft
            p.droopTravelMm[axle] = uint8_t(p.droopTravelMm[axle] / 2);
        }
    if (Has(m, kSprings)) // the wheels hop and the geometry is off
        for (auto& grip : p.tyreGripPercent) grip = std::remove_reference_t<decltype(grip)>(grip * 96 / 100);
}

bool DiscsCrack(double km, uint32_t seed) {
    seed ^= seed >> 15, seed *= 2246822519u, seed ^= seed >> 13, seed *= 3266489917u, seed ^= seed >> 16;
    return seed / 4294967296.0 < 1 - std::exp(-std::max(0.0, km) / kDiscsKm);
}
} // namespace gt2::backyard
