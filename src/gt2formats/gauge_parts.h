#pragma once
// The gauges of the Tuning Shop: a digital boost gauge and a wideband mixture gauge in place of the race
// HUD's small dials. They have no rows in the disc's tables; the car's configuration keeps them in the high half of
// CarConfig::byte7B, which the original leaves at 0. The low half has the drift parts (drift_parts.h).
#include <cstdint>

namespace gt2::gauges {
constexpr uint8_t kBoost = 0x10, kMixture = 0x40; // bought; the bit above it: on the car

constexpr bool Owned(uint8_t b, uint8_t gauge) { return (b & gauge) != 0; }
constexpr bool Fitted(uint8_t b, uint8_t gauge) { return Owned(b, gauge) && (b & gauge << 1); }
constexpr uint8_t With(uint8_t b, uint8_t gauge, bool fitted) { // bought with the first fitting
    return uint8_t(fitted ? b | gauge | gauge << 1 : (b | gauge) & ~(gauge << 1));
}
} // namespace gt2::gauges
