#pragma once
// The Banger Cup: old cars that wear out within one race. Everything goes by the share of the race that is done, so a short course is as hard on
// them as a long one, and by how the car is driven: who lifts before the red line, brakes early and keeps the tyres from sliding has more car left.
// Only this race has it, and everybody in it. The ignition is not in here: it dies as on any other road (race_faults.h), only more often.
// Free of the race and its picture.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace gt2::banger {
enum Part : int { kEngine, kGearbox, kBrakes, kTyres, kExhaust, kParts };
struct Lot { // what a car brings to the start
    std::array<double, kParts> worn{}; // 0..1, of its usual life
    double strain = 1;                 // what its backyard mods do to the engine (backyard::StrainOf)
};
struct Driving { // one step of 1/30 s
    double share = 0;    // of the race, done in this step
    double revs = 0;     // of the red line
    double throttle = 0, brake = 0; // 0..1
    double slide = 0;    // 0..1, how much of the rubber slides
    bool shifted = false;
};
constexpr double kTired = .7; // from here on it is felt and said; at 1 it is over: the engine stops, the others get bad

class Car {
public:
    Car() = default;
    Car(const Lot& lot, uint32_t seed);
    int Step(const Driving& now);          // the part that has just become tired or broken, -1 = none
    void Hurt(int part, double much) { used_[std::size_t(part)] = std::min(1.0, used_[std::size_t(part)] + much); } // at one blow; said by the next step
    double Used(int part) const { return used_[std::size_t(part)]; }
    double Gained(int part) const { return used_[std::size_t(part)] - start_[std::size_t(part)]; }
    bool Tired(int part) const { return used_[std::size_t(part)] >= kTired; }
    bool Broken(int part) const { return used_[std::size_t(part)] >= 1; }
    bool Dead() const { return Broken(kEngine); }
private:
    std::array<double, kParts> used_{}, start_{}, luck_{};
    std::array<int, kParts> told_{};
    double strain_ = 1, shift_ = .5;
};
// Where in the race (0..1) the coil or the injector gives up, more than 1 = not today.
double IgnitionDies(uint32_t seed, bool rival);
// What stays on the car: its usual wear `before` (0..1) and what the race has taken.
double Kept(double before, const Car& car, int part);
} // namespace gt2::banger
