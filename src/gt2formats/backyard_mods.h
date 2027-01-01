#pragma once
// Backyard Mods: what people do to a car nobody wants to spend money on. Kept apart from the Tuning Shop's parts. Every mod
// really does what it does to a car, and most of them wear the engine or the turbo faster. Only for cheap old cars.
//
// The marks live in bits of CarConfig that the original leaves at 0 for the player's cars: exhaustByte 3..7 (the builder writes 0..7), flags 0x20
// and the top bit of byte79 (a maker, 0..104, or 255 for none; the bit is turned over), steering 9..15 (car_wear.h has the bits below) and in
// byte7B a welded differential that is on the car but was never bought (drift_parts.h). A rival's car (flags & 1) has none. The mods that do nothing at all
// stand among the garage car's bought parts (career::GarageCar::partsOwned, the kinds from 0x32 on), which no part of the disc uses.
#include <cstdint>

#include "gt2formats/car_params.h"
#include "gt2formats/drift_parts.h"

namespace gt2::backyard {
enum Mod : int {
    kResistor,  // on the fuel temperature sensor of a diesel's electronic distributor pump: it injects more
    kFuelScrew, // of a mechanical injection pump
    kTiming,    // the distributor turned by ear
    kTee,       // an aquarium valve in the hose of the wastegate
    kBoostScrew, // a manual boost controller behind the ECU's back
    kLid,       // a carburettor's air cleaner with its lid upside down
    kAirbox,    // drilled
    kSilencer,  // cut out
    kSprings,   // cut
    kInterior,  // the rear seats and the spare wheel left at home
    kMap,       // "Stage 1" from a friend: written for some other engine
    kDrilled,   // the brake discs, on the pillar drill: they bite better and crack
    kEgr,       // the exhaust gas recirculation blanked with a piece of a beer can
    kCat,       // the catalyst, with a hammer and a pipe
    kWeld,      // the differential of a rear-driven car
    kSwitch,    // the radiator's fan on a switch, always on
    kBricks,    // over the driven rear wheels
    kCherry,    // a short round glass pack for a silencer
    kCone,      // an open filter that breathes the engine's hot air
    kBox,       // a cheap box between the fuel pressure sensor of a common rail diesel and its ECU: the pump gives more than the ECU knows
    kFake,      // a loudspeaker with a battery says psssht when the pedal comes up, in a car without a turbo (audio::TurboFit::fake)
    kMagnets, kSticker, kNitro, kFan, kCovers, // do nothing
    kMods
};
const char* NameOf(int mod);
constexpr bool Placebo(int mod) { return mod >= kMagnets; }
constexpr int OwnedKind(int placebo) { return 0x32 + placebo - kMagnets; } // of GarageCar::partsOwned, 0x32..0x36
constexpr uint32_t Bit(int mod) { return 1u << mod; }
constexpr int RivalOf(int mod) { // the two have one place on the car
    return mod == kTee ? kBoostScrew : mod == kBoostScrew ? kTee : mod == kSilencer ? kCherry : mod == kCherry ? kSilencer : mod == kAirbox ? kCone : mod == kCone ? kAirbox : -1;
}

constexpr int kMostPrice = 9000, kNewestYear = 2000; // a beater: what it costs used, and its model year
bool Beater(const CarParamTables& tables, uint32_t carId);

// The bits of CarConfig.
constexpr uint8_t kSoundBits = 7; // of exhaustByte: what the original keeps there
constexpr bool Ours(const CarConfig& c) { return !(c.flags & 1); }
constexpr uint8_t kNoMaker = 0x7F; // 255 with the top bit turned
constexpr bool ScrewMark(const CarConfig& c) { return c.byte79 != 255 && (c.byte79 == kNoMaker || c.byte79 & 0x80); }
constexpr uint8_t MakerOf(const CarConfig& c) { return ScrewMark(c) ? c.byte79 ^ 0x80 : c.byte79; }
// CarConfig::steering
constexpr uint16_t WordBit(int mod) {
    switch (mod) {
    case kDrilled: return 0x0200;
    case kEgr: return 0x0400;
    case kCat: return 0x0800;
    case kSwitch: return 0x1000;
    case kBricks: return 0x2000;
    case kCherry: return 0x4000;
    case kCone: return 0x8000;
    default: return 0;
    }
}
constexpr uint16_t kWordBits = 0xFE00;
constexpr uint8_t kWeldBits = drift::kWelded | drift::kWelded << 1;
constexpr bool WeldMark(const CarConfig& c) { return (c.byte7B & kWeldBits) == drift::kWelded << 1; }
constexpr bool Marked(const CarConfig& c) { // may have mods at all
    return Ours(c) && (c.exhaustByte & ~kSoundBits || c.flags & 0x20 || c.steering & kWordBits || ScrewMark(c) || WeldMark(c));
}
// The exhaust as it sounds: without its silencer, or with a glass pack, the car has the racing one's voice. Without the catalyst, or with the open
// filter, it is a little louder (the filter's own noise is not among the recorded sounds).
constexpr uint8_t ExhaustSound(const CarConfig& c) {
    if (!Ours(c) || c.exhaustByte & 3) return c.exhaustByte & kSoundBits;
    return uint8_t((c.exhaustByte & kSoundBits) | (c.exhaustByte & 0x40 || c.steering & WordBit(kCherry) ? 3 : c.steering & (WordBit(kCat) | WordBit(kCone)) ? 1 : 0));
}
// A real manual boost controller on an engine without electronics that has a turbo: carburettors, mechanical injection. It has the place of the
// kBoostScrew, which is for the cars with an ECU. Without one the boost stays what the wastegate's spring holds.
constexpr bool ScrewFitted(const CarConfig& c) { return Ours(c) && ScrewMark(c); }
constexpr void FitScrew(CarConfig& c, bool on) {
    if (Ours(c) && on != ScrewMark(c)) c.byte79 ^= 0x80;
}

uint32_t Sold(const CarParamTables& tables, const CarConfig& config);   // what can be done to this car at all
uint32_t Fitted(const CarParamTables& tables, const CarConfig& config); // but for those from kMagnets on
bool AirCooled(uint32_t carId);
uint32_t Active(const CarParamTables& tables, const CarConfig& config, const dyno::Parts& parts); // without those a real part has made useless
void Fit(const CarParamTables& tables, CarConfig& config, int mod, bool on); // takes RivalOf(mod) off

// What the marks do to the engine. dyno::Parts::backyard has them.
enum Luck { kGood, kPings, kLate }; // how the distributor or the map turned out: it goes by the model
int LuckOf(uint32_t carId);
double Torque(const dyno::Parts& parts, double revs /* share of the red line */); // times the engine's own
struct Mixture { double afr = 1, heat = 0, knock = 0, boost = 0; }; // times, degrees C, degrees, bar
Mixture MixtureOf(const dyno::Parts& parts);
struct Strain { double engine = 1, turbo = 1, injectors = 1; }; // times the usual wear
Strain StrainOf(const dyno::Parts& parts);

// On the record, after everything else: weight, springs, torque.
void Apply(sim::CarParams& params, const dyno::Parts& parts);
constexpr int kCutMm = 40, kSeatsKg = 30, kBricksKg = 40;
// Drilled discs crack in the end: whether they did in a race of `km`, and what plain ones from the scrapyard cost.
constexpr double kDiscsKm = 80;
constexpr int kDiscsPrice = 60;
bool DiscsCrack(double km, uint32_t seed);
} // namespace gt2::backyard
