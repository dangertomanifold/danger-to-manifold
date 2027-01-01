#pragma once
// The cone filter and the bigger throttle body of the Tuning Shop's intake page, the timing kit and the uprated water pump of its engine page.
// No parts of the disc's tables. The car keeps them in CarConfig::engineWord: there the builder leaves the number of the engine's sounds, which it
// takes from the engine's row every time and which is never above 23001. In the player's cars with the top bit set the word is ours and the builder
// leaves it alone; whoever needs the number asks SoundIdOf(). A game from before these parts puts the number back and the parts are gone, nothing worse.
#include <algorithm>
#include <cstdint>
#include <string_view>

#include "gt2formats/car_params.h"
#include "gt2formats/dyno_tune.h"

namespace gt2::extras {
enum Part : int { kFilter = 0, kThrottle = 1, kTiming = 2, kPump = 3, kParts = 4 };
constexpr uint16_t kOurs = 0x8000;
constexpr uint16_t Bought(int part) { return uint16_t(1 << part); }
constexpr uint16_t On(int part) { return uint16_t(16 << part); }

constexpr bool Marked(const CarConfig& c) { return !(c.flags & 1) && (c.engineWord & kOurs); }
constexpr bool Owned(const CarConfig& c, int part) { return Marked(c) && (c.engineWord & Bought(part)); }
constexpr bool Fitted(const CarConfig& c, int part) { return Owned(c, part) && (c.engineWord & On(part)); }
constexpr void Fit(CarConfig& c, int part, bool on) { // buys it too
    if (c.flags & 1) return;
    const uint16_t word = Marked(c) ? c.engineWord : kOurs;
    c.engineWord = uint16_t((word & ~On(part)) | Bought(part) | (on ? On(part) : 0));
}
constexpr uint8_t AllFitted(const CarConfig& c) {
    uint8_t out = 0;
    for (int p = 0; p < kParts; p++) out |= uint8_t(Fitted(c, p) ? 1 << p : 0);
    return out;
}
inline uint16_t SoundIdOf(const CarParamTables& tables, const CarConfig& c) { return Marked(c) ? tables.RowAs<EngineRow>(kTableEngine, c.engine).word0A : c.engineWord; }

constexpr bool Has(const dyno::Parts& p, int part) { return p.extras >> part & 1; }
// What the engine has room for. A rotary has no camshafts to drive, an air-cooled engine no water, a diesel and a carburettor no throttle body.
enum class Drive { kAny, kBelt, kChain, kNone }; // of the camshafts; kAny = not known for sure
Drive DriveOf(std::string_view carName);
bool Sells(uint32_t carId, std::string_view carName, const dyno::Parts& parts, int part);

// The torque with the intake parts against the same engine without them; `revs` 0..1 of the rev limit. Small, and mostly at the top: the big
// changes need cams or a turbo. With throttle bodies of its own (an NA tune's third stage) a bigger single one brings nothing.
double Torque(const dyno::Parts& p, double revs);
// How much slower the engine wears: the timing kit mostly in engines that rev high, the pump mostly in turbo cars.
double WearShare(const dyno::Parts& p, double topRpm);
double TurboWearShare(const dyno::Parts& p); // the pump cools a turbo's bearings too
// Degrees the pump takes off the coolant at full load.
inline double Cooling(const dyno::Parts& p, double boost) { return Has(p, kPump) ? p.Turbo() ? 5 + 3 * std::max(0.0, boost) : 3 : 0; }
void Apply(sim::CarParams& params, const dyno::Parts& parts);
} // namespace gt2::extras
