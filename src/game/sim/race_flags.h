#pragma once
#include <array>
#include <cstdint>
#include <span>

#include "game/sim/car_body.h"

namespace gt2::sim {

// Ours: the marshals. A car that stays off the road, or stands still on it, brings out the yellow flag: everybody runs on
// reduced power until the car is on its way again, and nobody passes a moving car from the flag to the incident. Whoever
// does keeps still less power until the place is given back. Nothing here is random, a replay waves the same flags.
class RaceFlags {
public:
    static constexpr int kCars = 16;
    static constexpr double kZone = 300;       // m before the incident
    static constexpr int32_t kPower = 0x4CD;   // 30 %
    static constexpr int32_t kPenalty = 0x266; // 15 %

    void Reset() { *this = RaceFlags{}; }
    // Once per 30 Hz step of a running race, before the cars move. `courseLength` 16.16 m.
    void Update(std::span<const CarBody* const> cars, int32_t courseLength);

    bool Yellow() const { return cause_ >= 0; }
    int Cause() const { return cause_; }                                          // the car the flag is out for
    bool Holds(size_t car) const { return Yellow() && ahead_[car] >= 0; }         // no overtaking here
    double Ahead(size_t car) const { return ahead_[car]; }                        // m to the incident, < 0 = not before it
    bool Penalised(size_t car) const { return penalty_[car] > 0; }                // it passed under yellow
    int32_t Power(size_t car) const { return !Yellow() && !Penalised(car) ? 0x1000 : int(car) == cause_ ? 0x1000 : Penalised(car) ? kPenalty : kPower; }

private:
    int cause_ = -1, shown_ = 0, clear_ = 0;
    std::array<uint16_t, kCars> trouble_{}, rest_{}, penalty_{};
    std::array<int8_t, kCars> passed_{};       // the car it has to let by again
    std::array<double, kCars> ahead_{};
    std::array<std::array<bool, kCars>, kCars> before_{}; // [a][b]: a was behind b, in the zone, at the last step
};

} // namespace gt2::sim
