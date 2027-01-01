#pragma once
// The manual conversion of the Tuning Shop, for a listed automatic (gt2formats/semi_auto.h): a manual gearbox with a clutch pedal and a lever. The other
// gearboxes of the shop are manuals, so such a car needs it first. No part of the disc's tables: two more bits of CarConfig::engineWord, next
// to those of shift_lockout.h. A car that got one of those gearboxes before there was a conversion has changed gear by hand since, and counts as converted.
#include "gt2formats/engine_extras.h"
#include "gt2formats/semi_auto.h"

namespace gt2::manual {
constexpr uint16_t kOwned = 0x400, kFitted = 0x800;
inline bool Automatic(uint32_t carId) { return ListedGearbox(carId) == Gearbox::kAutomatic; }
constexpr bool Owned(const CarConfig& c) { return extras::Marked(c) && c.engineWord & kOwned; }
constexpr bool Fitted(const CarConfig& c) { return Owned(c) && c.engineWord & kFitted; }
constexpr void Fit(CarConfig& c, bool on) { // buys it too
    if (c.flags & 1) return;
    const uint16_t word = extras::Marked(c) ? c.engineWord : extras::kOurs;
    c.engineWord = uint16_t((word & ~kFitted) | kOwned | (on ? kFitted : 0));
}
inline bool OtherGearbox(const CarParamTables& t, const CarConfig& c) { return t.RowAs<GearboxRow>(kTableGearbox, c.gearbox).stage != 0; }
inline bool Converted(const CarParamTables& t, const CarConfig& c) { return Fitted(c) || OtherGearbox(t, c); } // of an automatic; for ShiftsByHand
// A car of the player's under its name: without the word "Automatic" once it is none.
inline std::string NameOf(const CarParamTables& t, uint32_t carId, const CarConfig& c, const std::string& name) { return Converted(t, c) ? PlainCarName(name) : WithGearbox(carId, name); }
} // namespace gt2::manual
