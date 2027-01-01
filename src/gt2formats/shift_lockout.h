#pragma once
// The downshift lockout of the Tuning Shop, for a gearbox with a clutch pedal: a lower gear that would take the engine over its limit does
// not go in, so there is no money shift (tools/gt2game/gear_guard.h). No part of the disc's tables. It lives in two more bits of
// CarConfig::engineWord, next to the parts of engine_extras.h, whose top bit makes the word ours.
#include "gt2formats/engine_extras.h"
#include "gt2formats/semi_auto.h"

namespace gt2::lockout {
constexpr uint16_t kOwned = 0x100, kFitted = 0x200;
inline bool Sells(uint32_t carId) { return !SemiAutomatic(carId) || ListedGearbox(carId) == Gearbox::kAutomatic; } // an automatic once it is a manual (manual_swap.h); the others came with a computer that does the same
constexpr bool Owned(const CarConfig& c) { return extras::Marked(c) && c.engineWord & kOwned; }
constexpr bool Fitted(const CarConfig& c) { return Owned(c) && c.engineWord & kFitted; }
constexpr void Fit(CarConfig& c, bool on) { // buys it too
    if (c.flags & 1) return;
    const uint16_t word = extras::Marked(c) ? c.engineWord : extras::kOurs;
    c.engineWord = uint16_t((word & ~kFitted) | kOwned | (on ? kFitted : 0));
}
} // namespace gt2::lockout
