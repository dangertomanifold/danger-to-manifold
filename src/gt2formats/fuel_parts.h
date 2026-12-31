#pragma once
// The fuel and ignition parts of the Tuning Shop: bigger pumps and injectors, colder plugs, stronger coils. They have no
// rows in the disc's tables. The car's configuration keeps them in the high byte of CarConfig::torqueMultiplier100, which
// the original reads only for the rivals (flags & 1, at most 250) and leaves at 0 for the player's cars.
#include <cstdint>

#include "gt2formats/car_params.h"

namespace gt2::fuel {
enum Group : int { kFuel = 0, kIgnition = 1 };
constexpr int kStages = 2;

// Per group four bits: which stages are bought (1, 2), then the one on the car (0 = the stock part).
constexpr int Shift(int group) { return 8 + 4 * group; }
constexpr bool Ours(const CarConfig& c) { return !(c.flags & 1); }
constexpr int Fitted(const CarConfig& c, int group) { return Ours(c) ? c.torqueMultiplier100 >> (Shift(group) + 2) & 3 : 0; }
constexpr bool Owned(const CarConfig& c, int group, int stage) {
    return !stage || (Ours(c) && (c.torqueMultiplier100 >> Shift(group) & stage));
}
constexpr void Fit(CarConfig& c, int group, int stage) { // buys it too; 0 = back to the stock part
    if (!Ours(c)) return;
    const int bought = (c.torqueMultiplier100 >> Shift(group) & 3) | stage;
    c.torqueMultiplier100 = uint16_t((c.torqueMultiplier100 & ~(15 << Shift(group))) | (bought | stage << 2) << Shift(group));
}

// The electronic boost controller, in the same word's low byte: bought, and on the car.
constexpr uint16_t kController = 1, kControllerOn = 2;
constexpr bool ControllerOwned(const CarConfig& c) { return Ours(c) && (c.torqueMultiplier100 & kController); }
constexpr bool ControllerFitted(const CarConfig& c) { return ControllerOwned(c) && (c.torqueMultiplier100 & kControllerOn); }
constexpr void FitController(CarConfig& c, bool on) { // buys it too
    if (Ours(c)) c.torqueMultiplier100 = uint16_t((c.torqueMultiplier100 & ~kControllerOn) | kController | (on ? kControllerOn : 0));
}

// What the player last chose at the wheel and the car keeps: the traction control switched off, the pops (-1 = as the map has them), the valve of a
// sports exhaust closed.
constexpr uint16_t kTcsOff = 4;
constexpr int kPopsShift = 3; // 2 bits, 0 = the map's, else Map::pops + 1
constexpr bool TcsOff(const CarConfig& c) { return Ours(c) && (c.torqueMultiplier100 & kTcsOff); }
constexpr void SwitchTcs(CarConfig& c, bool on) {
    if (Ours(c)) c.torqueMultiplier100 = uint16_t((c.torqueMultiplier100 & ~kTcsOff) | (on ? 0 : kTcsOff));
}
constexpr uint16_t kValveShut = 32;
constexpr bool ValveShut(const CarConfig& c) { return Ours(c) && (c.torqueMultiplier100 & kValveShut); }
constexpr void OpenValve(CarConfig& c, bool open) {
    if (Ours(c)) c.torqueMultiplier100 = uint16_t((c.torqueMultiplier100 & ~kValveShut) | (open ? 0 : kValveShut));
}
constexpr int Pops(const CarConfig& c) { return Ours(c) ? (c.torqueMultiplier100 >> kPopsShift & 3) - 1 : -1; }
constexpr void SetPops(CarConfig& c, int pops) {
    if (Ours(c)) c.torqueMultiplier100 = uint16_t((c.torqueMultiplier100 & ~(3 << kPopsShift)) | (pops + 1) << kPopsShift);
}
// The player's own cars carry this mark from v132 on: their sharp cams (an NA tune) give the bottom away for the top. The rivals, the cars as sold and
// the replays driven before have none and keep the disc's curve.
constexpr uint16_t kSharpCams = 64;
constexpr bool SharpCams(const CarConfig& c) { return Ours(c) && (c.torqueMultiplier100 & kSharpCams); }
constexpr void MarkSharpCams(CarConfig& c) {
    if (Ours(c)) c.torqueMultiplier100 |= kSharpCams;
}
// The player's own cars carry this mark from v141 on: the pump and the injectors (a diesel's nozzles) are sold apart from the turbo kits. In any
// other car, the rivals included, a kit from Stage 2 on brings the first set, as it did before.
constexpr uint16_t kFuelApart = 128;
constexpr bool FuelApart(const CarConfig& c) { return Ours(c) && (c.torqueMultiplier100 & kFuelApart); }
constexpr void MarkFuelApart(CarConfig& c) {
    if (Ours(c)) c.torqueMultiplier100 |= kFuelApart;
}
constexpr void Give(CarConfig& c, int group, int stage) { // into the garage, not onto the car
    if (Ours(c)) c.torqueMultiplier100 = uint16_t(c.torqueMultiplier100 | stage << Shift(group));
}
} // namespace gt2::fuel
