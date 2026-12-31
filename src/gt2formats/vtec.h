#pragma once
// Variable valve timing. kLift: two cam profiles, as in DOHC VTEC, MIVEC, VVL and VVTL-i, a clear step in torque and
// sound. kSwitch: the intake cam turns between two positions, a gentle step without a sound of its own. kWindow: the same positions, but
// the disc's curve has the factory's setting in it, so that nothing is marked. kSmooth: it turns all the time.
// Single cam VTEC engines and race cars are not here.
#include <cstdint>

#include "gt2formats/car_params.h"

namespace gt2::vtec {

enum class Kind : uint8_t { kNone, kLift, kSwitch, kSmooth, kWindow };
struct Engine {
    int factory = 0, ideal = 0; // rpm of the changeover; `ideal` of a typical stock engine; 0 = nothing changes over
    Kind kind = Kind::kNone;
    const char* name = ""; // what the maker calls it
    bool Turns() const { return kind == Kind::kSwitch || kind == Kind::kSmooth || kind == Kind::kWindow; } // fills the bottom and the middle of the range (FillLow in car_params.cpp)
};
Engine EngineOf(uint32_t carId);

// The player's own cars carry this mark: their engine really changes over. The rivals, the cars as sold and the replays driven before have none and
// keep the disc's curve; they only sound like it.
constexpr uint8_t kMark = 0x10; // CarConfig::flags
constexpr bool Marked(const CarConfig& c) { return c.flags & kMark; }
bool Mark(const CarParamTables& tables, CarConfig& config); // true when it was not marked before

int ChangeoverOf(const CarParamTables& tables, const CarConfig& config); // the rpm this car changes its cam profile at, marked or not; 0 = it does not (kSwitch neither: it is not heard)

} // namespace gt2::vtec
