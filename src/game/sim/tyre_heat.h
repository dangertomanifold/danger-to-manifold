#pragma once
// Ours: the temperature of the player's four tyres. What a tyre rubs off sliding, along or across, heats it, rolling keeps it
// warm and the air cools it. Cold rubber grips a little less, rubber at its best temperature exactly as much as the original's,
// overheated rubber less again, and it wears faster. The factor is never above one, so nobody gains on the original; the
// other cars, licences, time trials and the quarter mile know nothing of it (SimConstants::tyreHeat).
// Only + - * / and square roots, like the Street physics: a recorded input always gives the same race.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "game/sim/car_body.h"
#include "game/sim/tyres.h"

namespace gt2::sim::heat {
constexpr double kAir = 25, kMost = 190;     // C
constexpr double kRub = 1.55, kRubFull = 6;  // C a second for a metre a second of sliding under the tyre's own load; it levels off
constexpr double kBite = 2.5;  // below about so many metres a second a tyre works without sliding much and warms little
constexpr double kRoll = 0.042;              // C a second for a metre a second of rolling
constexpr double kStill = 0.030, kWind = 0.0010; // the share over the air that goes in a second, standing and for a metre a second
constexpr double kBelow = 5;                // a race starts this much under the best temperature: the lap to the grid
constexpr double kFallsFor = 60;             // so far over its best the grip has lost kHotLoss
constexpr double kHotLoss = .15;

// 0 = road tyres .. 1 = the softest slicks, from the grip of the compound. CarBody::tyreRubber keeps it as 1..255, 0 = no temperatures.
inline uint8_t RubberOf(int gripPercent) { return uint8_t(1 + std::lround(254 * std::clamp((gripPercent - 100) / 75., 0., 1.))); }
inline double Race(const CarBody& body) { return (body.tyreRubber - 1) / 254.; }
inline double Low(const CarBody& body) { return 55 + 7 * Race(body); }   // the best temperature begins
inline double High(const CarBody& body) { return 104 + 10 * Race(body); } // and ends
inline double ColdLoss(const CarBody& body) { return .05 + .05 * Race(body); } // at the temperature of the air
inline double Degrees(const CarBody& body, uint32_t w) { return body.tyreHeat[w] / 128.; }

// -1 = as cold as the air .. 0 = at its best .. 1 = kHotLoss of the grip gone.
inline double Level(const CarBody& body, uint32_t w) {
    const double t = Degrees(body, w), low = Low(body), high = High(body);
    return t < low ? -std::min(1., (low - t) / (low - kAir)) : t > high ? std::min(1., (t - high) / kFallsFor) : 0;
}
// `coldAlready`: a race with tyre wear of its own takes the grip of cold tyres itself.
inline double Grip(const CarBody& body, uint32_t w, bool coldAlready) {
    const double level = Level(body, w);
    return level < 0 ? (coldAlready ? 1 : 1 + ColdLoss(body) * level) : 1 - kHotLoss * level;
}
inline double WearFaster(const CarBody& body, uint32_t w) { return 1 + 2 * std::max(0., Level(body, w)); }

inline void Start(CarBody& body) {
    for (uint16_t& t : body.tyreHeat) t = body.tyreRubber ? uint16_t((Low(body) - kBelow) * 128) : uint16_t(0);
}

// Once a step, after the forces of the tyres.
inline void Step(CarBody& body, const CarScratch& block) {
    const double dt = body.stepTime / 65536.;
    for (uint32_t w = 0; w < 4; w++) {
        const Wheel& wheel = body.wheels[w];
        const WheelScratch& record = block.wheels[w];
        double t = Degrees(body, w);
        const double u = wheel.contactForwardSpeed / 4096., v = wheel.contactLateralSpeed / 4096., rim = std::abs(wheel.rimSpeed / 4096.);
        double gain = 0;
        if (wheel.load > 0) {
            const double c = record.steerCos / 4096., s = record.steerSin / 4096.;
            const double along = std::abs((double(wheel.driveForce) + wheel.brakeForce) / wheel.load * (c * u - s * v - wheel.rimSpeed / 4096.));
            const double across = std::abs(double(wheel.lateralForce) / wheel.load * (s * u + c * v));
            const double own = std::clamp(wheel.load / (std::abs(double(body.sprungWeightPerAxle[w >> 1])) / 2 + 1), 0., 2.); // the outside tyres do the work
            const double rub = std::min(60., along + across) * own;
            gain = kRub * rub * rub / (rub + kBite) / (1 + rub / kRubFull) + kRoll * std::min(rim, 90.);
        }
        t += (gain - (kStill + kWind * std::min(std::sqrt(u * u + v * v), 90.)) * (t - kAir)) * dt;
        body.tyreHeat[w] = uint16_t(std::clamp(t, kAir, kMost) * 128 + .5);
    }
}
} // namespace gt2::sim::heat
