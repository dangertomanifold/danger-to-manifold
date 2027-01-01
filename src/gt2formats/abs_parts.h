#pragma once
// Anti-lock brakes. The original gives them to every car; here only those have them that left the factory with them, and a kit
// for the rest is in the Tuning Shop. Without them the last part of the brake pedal locks the wheels, gently (ApplyBrakeAssist
// in game/sim/drivetrain.cpp), for the car driven with a pad (SimConstants::lockUps); rivals, licences, time trials and the
// quarter mile know nothing of it. The kit lives in the two top bits of CarConfig::tcsLevel, whose own values end at 50 (asmLevel goes to 100).
#include <algorithm>
#include <cstdint>
#include <vector>

#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"

namespace gt2::abs {
constexpr uint8_t kFitted = 0x80, kOwned = 0x40, kBits = kFitted | kOwned;
constexpr int Level(const CarConfig& c) { return c.tcsLevel & ~kBits; } // what the original keeps there
constexpr uint8_t WithLevel(uint8_t kept, int level) { return uint8_t((kept & kBits) | (level & ~kBits)); }
constexpr bool KitOwned(const CarConfig& c) { return !(c.flags & 1) && c.tcsLevel & kBits; }
constexpr bool KitFitted(const CarConfig& c) { return !(c.flags & 1) && c.tcsLevel & kFitted; }
constexpr void FitKit(CarConfig& c, bool on) { c.tcsLevel = uint8_t((c.tcsLevel & ~kBits) | kOwned | (on ? kFitted : 0)); } // buys it too

inline bool Factory(uint32_t carId) { // did the car leave the factory with them
    static const std::vector<uint32_t> without = [] {
        std::vector<uint32_t> ids;
        for (const char* id : {
#include "gt2formats/no_abs_cars.inc"
             }) ids.push_back(PackCarId(id));
        std::sort(ids.begin(), ids.end());
        return ids;
    }();
    return !std::binary_search(without.begin(), without.end(), carId);
}
inline bool InController(uint32_t carId) { return carId == PackCarId("zsu3n"); } // its brake controller is sold as an adjustable ABS

// Has the car them now: from the factory, as the kit, or as a part of something else that cannot do without.
inline bool Has(const CarParamTables& t, const CarConfig& c) {
    const uint32_t carId = t.RowAs<EngineRow>(kTableEngine, c.engine).carId;
    if (Factory(carId) || KitFitted(c) || t.RowAs<AsmRow>(kTableAsm, c.activeStability).asmYawGain100) return true;
    const auto& rows = t.CarRows(kTableBrakeController, carId);
    return InController(carId) && !rows.empty() && c.brakeController != rows[0];
}
enum class State { kNone, kFactory, kKit }; // what the pages say of a car
inline State Of(const CarParamTables& t, const CarConfig& c) {
    if (!Has(t, c)) return State::kNone;
    return Factory(t.RowAs<EngineRow>(kTableEngine, c.engine).carId) ? State::kFactory : State::kKit;
}
} // namespace gt2::abs
