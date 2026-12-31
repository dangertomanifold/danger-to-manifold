#pragma once
// The drift parts of rear-driven garage cars: a welded differential and a steering angle kit. Like the
// gauges they have no rows in the disc's tables; the car's configuration keeps them in the low half of CarConfig::byte7B.
#include <algorithm>
#include <cstdint>

#include "gt2formats/gauge_parts.h"

namespace gt2::drift {
constexpr uint8_t kWelded = 0x01, kAngleKit = 0x04; // bought; the bit above it: on the car
constexpr int kLockDeg = 60;                        // the wheels' angle with the kit

constexpr bool Owned(uint8_t b, uint8_t part) { return gauges::Owned(b, part); }
constexpr bool Fitted(uint8_t b, uint8_t part) { return gauges::Fitted(b, part); }
constexpr uint8_t With(uint8_t b, uint8_t part, bool fitted) { return gauges::With(b, part, fitted); }

template <class Params> void Apply(Params& p, uint8_t b) {
    if (Fitted(b, kWelded)) p.diffTypeCode[1] = 1; // both rear wheels always turn together
    if (Fitted(b, kAngleKit)) {
        p.steerLockDeg = uint8_t(std::max<int>(p.steerLockDeg, kLockDeg));
        p.steerRateDeg = uint8_t(std::max<int>(p.steerRateDeg, kLockDeg)); // how far a pad counter-steers
    }
}

// A hydraulic handbrake, for every car: a lever with a master cylinder of its own on the rear brakes. Bought and fitted are the
// bits 2 and 3 of CarConfig::flags, which nothing else uses. A rival's car (bit 0) has none. The physics knows it by the torque.
constexpr uint8_t kHydro = 0x04, kHydroTorque = 255; // the stock levers have 50 or 60
template <class Config> constexpr bool HydroOwned(const Config& c) { return !(c.flags & 1) && Owned(c.flags, kHydro); }
template <class Config> constexpr bool HydroFitted(const Config& c) { return !(c.flags & 1) && Fitted(c.flags, kHydro); }
template <class Config> constexpr void FitHydro(Config& c, bool on) { // buys it too
    if (!(c.flags & 1)) c.flags = With(c.flags, kHydro, on);
}
} // namespace gt2::drift
