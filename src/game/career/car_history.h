#pragma once
// What each garage car has been through: dyno runs with their curves, and races. A car is known by a number
// in its configuration (CarConfig::word7E, unused by the original), so its history follows it through the garage and the
// saves. The store is a text file, one line per entry, only ever appended.
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "gt2formats/chassis_wear.h"

namespace gt2 { class CarParamTables; }
namespace gt2::career {
struct GarageCar;

namespace history {

struct Entry {
    enum Kind : char { kArrived = 'B', kRun = 'D', kParts = 'P', kMap = 'M', kTuner = 'T', kRace = 'R', kQuarter = 'Q', kDrift = 'S', kChassis = 'C', kLoose = 'E' };
    char kind = kRun;
    uint32_t day = 0;
    // A dyno run: the torque from 1500 rpm on, every 100 rpm (Nm x 10), and the parts fitted (the shops' numbering).
    std::vector<int> torque10;
    std::vector<int> parts;
    double power = 0, hotPower = 0, percent = 0;
    // A race: the place, the laps, the course and its length (`value`, km x 10). kArrived: `value` is the price and `laps`
    // the mileage of a used car (km / 100), `position` 1 when the clock had been turned back. A quarter mile: `value` is the time (ms), `position` the speed at its end (km/h x
    // 10), `laps` the time to 100 km/h (ms, 0 = never), `power` what the engine made and `text` who drove (quarter::NoteOf).
    // A drift contest: `value` the points, `position` the best slide's, `laps` the largest angle (degrees), `percent` the longest
    // slide (s), `text` the course.
    int position = 0, laps = 0, value = 0;
    std::string text;
    bool Measured() const { return !torque10.empty(); }
    bool operator==(const Entry&) const = default;
};

inline constexpr int kFirstRpm = 1500, kRpmStep = 100;

// Without a path the history lives in memory. Lines that cannot be read are skipped.
void SetStore(const std::filesystem::path& path);
std::vector<Entry> Of(const GarageCar& car); // oldest first, without the states of the chassis
// Adds to the car's history; a car without a number gets one (the caller saves the garage as usual).
void Add(GarageCar& car, const Entry& entry);
// The tyres and brakes that are on the car (gt2formats/chassis_wear.h): the last state written with these rows of the tables. New ones are new.
chassis::Wear ChassisOf(const GarageCar& car);
void KeepChassis(GarageCar& car, const chassis::Wear& wear, uint32_t day); // nothing is written when nothing has changed
// The random events of the backyard (gt2formats/backyard_events.h) and what they left badly fitted, written down the moment the dice fall.
struct Loose { int mod = 0, trouble = 0; bool known = false; bool operator==(const Loose&) const = default; }; // known: the driver has noticed
std::vector<Loose> LooseOn(const GarageCar& car); // all that was written; the caller asks whether the mod is still on
void KeepLoose(GarageCar& car, const std::vector<Loose>& loose, uint32_t day, int event = -1, int mod = 0); // event: it happened now, to this mod
std::vector<Loose> LooseNow(const CarParamTables& t, const GarageCar& car); // of the mods that are still on
int LastEvent();                                             // of all cars, -1 = none yet
bool HadEvent(const GarageCar& car, int mod, uint32_t day); // this mod on this car today
// For a car whose number was overwritten: the only book of this model that no number in `others` has, else none (a new one starts).
void FindAgain(GarageCar& car, const std::vector<uint16_t>& others);
double Km(const GarageCar& car); // on the clock: what it came with and its races
bool TurnedBack(const GarageCar& car); // its clock, by a private seller (kArrived: `position` = 1)
std::optional<Entry> BestQuarter(const GarageCar& car); // its quickest quarter mile
// Every quarter mile of every car that ever was in the garage, the quickest first (of two alike the older one). The same car
// with the same power and time stands there once; of the runs somebody drove (`text`) only the quickest with that power.
struct Quarter {
    uint16_t number = 0; // the car's
    uint32_t carId = 0;
    Entry entry;
};
std::vector<Quarter> Quarters();
std::vector<Quarter> Drifts(const std::string& course); // the drift contests on a course, the most points first
bool Known(const std::string& arrival); // whether a car arrived with this text

} // namespace history
} // namespace gt2::career
