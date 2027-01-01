#pragma once
// Wear of the garage cars: oil, engine, turbo and clutch. It lives in the car's own configuration
// (CarConfig::word7C and word80, unused by the original), so it follows the saves; a rival's car has none.
// Races wear the parts by distance; knock, a lean mixture, boost beyond the stock rods, antilag, a smoke map and a slipping clutch wear them
// faster. The Workshop makes them good again.
// Two more can fail for good: the ignition coils and the injectors (a carburettor's jets, a diesel's nozzles). They live in CarConfig::steering,
// the row of a table that has only one (StockSteering), in steps of 1/15, bit 8 the fault code (with dead injectors, which always have one, 0 = they cut out); the bits above
// are the backyard's (backyard_mods.h).
#include <cstdint>
#include <string>
#include <vector>

#include "gt2formats/dyno_tune.h"

namespace gt2::wear {

struct Wear { // 0 = like new, 1 = worn out
    double oil = 0, engine = 0, turbo = 0, clutch = 0;
    double coils = 0, injectors = 0; // 1 = dead
    bool code = false;               // one of them died and its fault code is still stored: only a scanner ends the limp mode
    bool cleared = false;            // during a race only: the code is gone for a while although the part is dead
    bool drops = false;              // the dead injectors cut out; else they are clogged, a diesel's pour
    bool operator==(const Wear&) const = default;
};
Wear Of(const CarConfig& config);
void Put(CarConfig& config, const Wear& wear); // in steps of 1/250

struct Use { // of a race
    double km = 0;
    double peakNm = 0; // of the engine as raced, for the clutch
    bool start = true; // from a standstill
};
struct Causes { bool heat = false, knock = false, lean = false, rods = false, antilag = false, clutch = false, oil = false, smoke = false; uint32_t backyard = 0; double egt = 0; }; // what wore the car faster
// `map` = the map the car ran (dyno::CurrentMap), null for a car without one.
Wear After(Wear wear, const dyno::Parts& parts, const dyno::Map* map, const Use& use, Causes* causes = nullptr);

double EnginePower(const Wear& wear); // the share of the power left
constexpr double kTurboSound = .2;      // a turbo worn less than this works like a new one
// The lamp on the dash of a car that makes `power` of what it did when fresh: 0 none, 1 check engine, 2 stop engine.
constexpr int EngineLamp(double power) { return power < .7 ? 2 : power < .85 ? 1 : 0; }
double TurboBoost(const Wear& wear);    // the share of its boost the turbo still makes: 0 with a dead one
// Both together on an engine with this map, at one engine speed.
double PowerLeft(const Wear& wear, const dyno::Parts& parts, const dyno::Map& map, double rpm);
double ClutchHold(const Wear& wear);
int TurboLag100(const Wear& wear, const dyno::Parts& parts); // how much later the turbo reaches its boost, rpm / 100
// BuildCarParams calls this last.
void Apply(sim::CarParams& params, const Wear& wear, const dyno::Parts& parts, const dyno::Map& map);

// What is broken: the lamp of the dash stays on until the Workshop has mended it.
struct Fault {
    int kind = 0; // the part, kService + ...
    int lamp = 1; // as EngineLamp
    const char *name = "", *label = "", *text = "", *cure = ""; // label: short, in capitals
};
constexpr double kClogged = .5, kLowOilPressure = .7, kTurboWorn = .5; // from here on the injectors, the engine and the turbo have one
// What the player is told of an engine and a turbo that lose power: nothing before a tenth is gone, and to rebuild it only when it has a fault. Empty = fine.
constexpr double kNoticed = .9;
std::string EngineNote(const Wear& wear);
std::string TurboNote(const Wear& wear);
std::vector<Fault> FaultsOf(const Wear& wear, const dyno::Parts& parts); // the worst first
bool LimpMode(const Wear& wear, const dyno::Parts& parts); // the ECU saves the engine: few revs, no boost
// A dead engine: it does not start until the Workshop has rebuilt it. Races wear an engine down, but never so far; a car sold for spares or repair has one.
constexpr double kWornOut = 249 / 250.;
inline bool NoStart(const Wear& wear) { return wear.engine > kWornOut + .001; }
inline bool Dead(const Wear& wear) { return wear.coils >= 1 || wear.injectors >= 1; }
constexpr int kScanner = 0x56; // Fault::kind of a stored code
constexpr int kBlanked = 0x5F; // of the backyard's EGR blank: a lamp, nothing else, until it is taken out
int Lamp(const Wear& wear, const dyno::Parts& parts, double power); // the dash of a car that makes `power` of what it did when fresh
// After a race of `km`: the coils and the injectors in the steps the car can keep, by chance (`seed`) so that short races count too; old coils burn
// out in one go. The rest as in `after`.
Wear Settled(const Wear& before, const Wear& after, const dyno::Parts& parts, double km, uint32_t seed);

// The same after a race in which they had their say (race_faults.h): what has happened to them stays, nothing more does.
struct RoadEnd { bool live = false, coil = false, injectors = false, drops = false, code = false; }; // dead, dead, how, stored; not live: this race had no such faults
Wear Settled(const Wear& before, const Wear& after, const RoadEnd& end, uint32_t seed);
// Bad injectors and the mixture: a petrol engine (or clogged jets) runs lean, a diesel's pour. What the gauge reads more or less at full load, and the exhaust's degrees more.
double MixtureOff(const Wear& wear, const dyno::Parts& parts);
double ExhaustHotter(const Wear& wear);
constexpr double kSurges = .45; // a turbo worn so far cannot hold its boost: it wavers
int Surge(const Wear& wear, const dyno::Parts& parts); // by so many per cent
int LimpRevs(int revLimitRpm100, bool diesel); // the limit of the limp mode, rpm / 100 (a diesel: 2500 to 3000); 0 = the car names none

// The service: 0x50 oil, 0x51 clutch, 0x52 turbo, 0x53 engine; those the pit crew can do. In the Workshop also 0x54 coils, 0x55 injectors.
constexpr int kService = 0x50, kServices = 4, kRepairs = 6;
double& Part(Wear& wear, int kind);
// Cr. partPrice = a new clutch or turbo of the fitted stage (0 = not known): a repair never costs as much as that, also
// when the part is a cheap used one from another car.
int ServicePrice(int kind, uint32_t carPrice, const dyno::Parts& parts, const Wear& wear, int partPrice = 0);
// The Workshop: a rebuild is cheap, but leaves kRebuilt of the wear, and a part with less than kBeyond of its life left cannot be rebuilt (an engine
// always can). 0 = not offered.
constexpr double kRebuilt = .05, kBeyond = .15;
int RebuildPrice(int kind, uint32_t carPrice, const dyno::Parts& parts, const Wear& wear, int partPrice = 0);
int NewPrice(int kind, uint32_t carPrice, const dyno::Parts& parts, int partPrice = 0);
// A new part of the shops' kinds is a fresh one (career::PartRow's numbering).
void FreshPart(CarConfig& config, int kind);

} // namespace gt2::wear
