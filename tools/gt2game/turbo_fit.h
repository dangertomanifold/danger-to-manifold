#pragma once
// Which recorded engine a car has (game/audio/engine_kits.h), and what the turbo of a car sounds like off the throttle, from its parts and its map (game/audio/turbo_sounds.h).
#include "game/audio/engine_kits.h"
#include "game/audio/race_audio.h"
#include "game/audio/turbo_sounds.h"
#include "game/audio/computed_engine.h"
#include "game/audio/two_valve_engines.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/vtec.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/gtmode_tables.h"
#include <set>
#include <string>

namespace gt2game {

inline gt2::audio::TurboFit TurboFitOf(const gt2::CarParamTables& tables, const gt2::CarConfig& config) {
    const gt2::dyno::Parts parts = gt2::DynoPartsOf(tables, config);
    gt2::audio::TurboFit fit = gt2::audio::TurboFitOf(parts, gt2::dyno::RunningMap(config, parts));
    fit.bar *= gt2::wear::TurboBoost(gt2::wear::Of(config)); // a tired one has less to let out
    return fit;
}

inline gt2::audio::EngineKit EngineKitOf(const gt2::CarParamTables& tables, const gt2::CarConfig& config) {
    const uint32_t id = tables.RowAs<gt2::EngineRow>(gt2::kTableEngine, config.engine).carId;
    if (gt2::audio::EngineFamilyOf(id) == gt2::audio::EngineFamily::kOther) return gt2::audio::EngineKit::kNone;
    return gt2::audio::EngineKitOf(id, gt2::DynoPartsOf(tables, config).Turbo());
}

// A car on carburettors pops off the throttle by itself (game/audio/exhaust_pops.h): what it has, and how it is set.
inline void FitCarburettors(gt2::audio::CarSoundSetup& setup, const gt2::CarParamTables& tables, const gt2::CarConfig& config) {
    using namespace gt2;
    const dyno::Parts parts = DynoPartsOf(tables, config);
    if (!parts.carburettor) return;
    const EngineRow& row = tables.RowAs<EngineRow>(kTableEngine, config.engine);
    const EngineTuneRow& tune = tables.RowAs<EngineTuneRow>(kTableNaTune, config.naTune);
    const std::string id = UnpackCarId(row.carId);
    const bool racing = id == "zft2n" || (id.size() == 5 && id[0] != 'z' && id[4] == 'r'); // the Group 2 Fiat as well
    setup.carburettors = audio::CarburettorFitOf(parts, dyno::Injected(row.carId), racing, tune.stage, std::max(backyard::ExhaustSound(config) & 3, racing ? 2 : 0), (row.revLimitRpm100 + (parts.cams ? tune.revLimitShift100 : 0)) * 100);
    setup.carburettorPops = audio::CarburettorPopsOf(setup.carburettors, parts, dyno::CurrentMap(config.pad82, parts));
}

// What a computed engine is made from (game/audio/computed_engine.h): the layout and the size as the tables name them, the parts and the map.
// `names` = carparam/usa_unistrdb.dat.
inline gt2::audio::computed::Car ComputedCarOf(const gt2::CarParamTables& tables, const std::vector<std::u16string>& names, const gt2::CarConfig& config, bool player) {
    using namespace gt2;
    using Computed = audio::computed::Car;
    const EngineRow& row = tables.RowAs<EngineRow>(kTableEngine, config.engine);
    const auto word = [](const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); };
    Computed car;
    if (const uint16_t layout = word(row.raw04); layout < names.size()) car.layout = Utf16ToUtf8(names[layout]);
    car.cc = word(row.raw2C);
    car.idle = row.idleRpm10 * 10, car.limit = std::max(2000, row.revLimitRpm100 * 100);
    car.diesel = dyno::Diesel(row.carId);
    const std::string id = UnpackCarId(row.carId);
    car.racing = id.size() == 5 && id[0] != 'z' && id[4] == 'r';
    // GT2 names the maker in the id's first letter; GT4's own are listed: Silvia, 180SX, Sileighty, 270R, 240SX and Primera (Infiniti G20).
    static const std::set<std::string> gt4Sr20{"z0104", "z0307", "z0482", "z0512", "z0526", "z0608", "z0644", "z0835", "z0920", "z0921", "z0922", "z0923", "z0996", "z0873"};
    car.sr20 = car.cc == 1998 && !car.racing && (id[0] == 'n' || gt4Sr20.contains(id));
    car.ownM54 = audio::EngineFamilyOf(row.carId) == audio::EngineFamily::kM54;
    using Family = audio::EngineFamily;
    switch (audio::EngineFamilyOf(row.carId)) {
        case Family::kJz: car.own = Computed::kJz; break;
        case Family::kRb: car.own = Computed::kRb; break;
        case Family::kAe86: case Family::kAe86Street: car.own = Computed::k4a; break;
        case Family::kB16: car.own = Computed::kB16; break;
        case Family::kEvo2: car.own = Computed::kEvo2; break;
        case Family::kRotary: car.own = Computed::k13b; break;
        default: break;
    }
    if (id == "zia6n") car.own = Computed::kAlfaV6;
    car.vtec = vtec::ChangeoverOf(tables, config);
    car.breathThenSurge = id == "zbc3n";
    car.twoValve = audio::OldTwoValve(id);
    if (id == "zbj5n") car.howlHz = 525; // M135i: one note stood out near 5200 rpm
    car.exhaustStage = backyard::ExhaustSound(config) & 3;
    car.seed = row.carId;
    car.player = player;
    const dyno::Parts parts = DynoPartsOf(tables, config);
    // Cars of the tuning houses whose computer the parts tables do not tell of: Mine's and Spoon.
    static const std::set<std::string> tuners{"n2m2n", "n2m3n", "n2m4n", "m2m5n", "z0233", "z0234", "z0213", "z0214", "z0531", "z0839"};
    // Road cars the tables sell no Computer for: their ECU can be tuned as it is, but it is the maker's. And the Prius, the first cars of all, a Midget.
    static const std::set<std::string> makers{"t2prn", "z0311", "z0314", "z0326", "z0342", "z0360", "z0406", "z0481", "z0483", "z0496", "z0543", "z0561", "z0579", "z0677", "z0680", "z0895", "z0978", "z0979", "z1030", "z1043", "z1074"};
    const auto sold = FindCatalogueRow(tables, row.carId);
    const bool race = car.racing || id == "zft2n" || (sold && CarCatalogueAt(tables, *sold).raceCar);
    const bool map = config.pad82 != 0 && config.pad82 != dyno::kNoMap; // somebody has been at it
    car.tunedEcu = race || tuners.contains(id) || (!parts.carburettor && ((parts.BoughtEcu() && (map || !makers.contains(id))) || (parts.factoryEcu && map)));
    if (parts.carburettor) {
        audio::CarSoundSetup setup;
        FitCarburettors(setup, tables, config);
        car.carburettors = setup.carburettorPops.strength;
    }
    if (parts.Turbo()) {
        const audio::TurboFit fit = TurboFitOf(tables, config);
        car.boost = std::max(0.3, fit.bar);
        car.smallTurbo = fit.spool == audio::TurboFit::kSmall, car.bigTurbo = fit.spool == audio::TurboFit::kBig;
        car.turbo = !parts.turboStage ? parts.antilagStage == 0 ? Computed::kRacingCar : Computed::kFactory
                  : parts.turboStage == 1 ? Computed::kSport : parts.turboStage == 2 ? Computed::kRace : Computed::kFlutter;
    }
    return car;
}

} // namespace gt2game
