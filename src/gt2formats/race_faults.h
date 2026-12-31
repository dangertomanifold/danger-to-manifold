#pragma once
// Parts that give up during a race.
// - A worn ignition coil misfires now and then, more often the worse it is; a hard misfire makes the ECU store a code and go into limp mode, and one
//   day the coil is dead.
// - A worn injector does as a coil does, but less often; a dead one cuts out again and again, or its spray is gone: lean and hot in a petrol engine,
//   too much fuel in a diesel.
// - A worn turbo cannot hold its boost. It wavers all the time, now and then it falls right off, and then the ECU stores BOOST DEVIATION.
// The scanner in the car clears the code: with a worn part that lasts until the next time, with a dead one a few corners or half a lap.
// Free of the race and its picture: the player's car and the rivals' run on it.
#include <cstdint>

#include "gt2formats/car_wear.h"

namespace gt2::wear {

class RoadTrouble {
public:
    static constexpr double kWorn = .5; // from here on a coil or an injector misfires
    enum What { kNone, kCoil, kInjector, kTurbo };
    // `diesAt` = the worst of coil and injector after so many km of the race, negative = by chance, as worn as they are.
    RoadTrouble() = default;
    RoadTrouble(const Wear& wear, const dyno::Parts& parts, uint32_t seed, double diesAt = -1);
    struct Now { bool cut = false, began = false, changed = false; What what = kNone; }; // no spark in this step; the first of a misfire or of a fall of the boost; Apply gives another car; whose fault
    Now Step(double km, bool pulling); // 1/30 s; km since the start, the throttle open
    bool Clear();                      // the scanner; false = there is no code
    void Mended(const Wear& wear);     // the crew was at it
    bool Dead() const { return coil_.dead || injector_.dead; }
    bool Limp() const { return code_; }
    bool Misfires() const { return !Dead() && (coil_.worn >= kWorn || injector_.worn >= kWorn); }
    int Surge() const { return code_ ? 0 : falls_ > 0 ? 80 : surge_; } // per cent of the boost it wavers by; in limp mode there is none
    What Culprit() const { return culprit_; } // of the code or the last trouble
    RoadEnd End() const { return {true, coil_.dead, injector_.dead, injector_.dead && drops_, code_}; }
    Wear On(Wear wear) const;          // the car's wear with what has happened since

private:
    struct Part { double worn = 0, diesAt = 1e9; bool dead = false; };
    double Uniform();
    void Lot(Part& part, double km); // when it dies
    bool spark_ = false, ecu_ = false, jets_ = false; // a petrol engine; limp mode exists; a carburettor
    dyno::Parts parts_;
    Part coil_, injector_;
    bool code_ = false, drops_ = false;
    What culprit_ = kNone;
    double turbo_ = 0;
    int surge_ = 0, falls_ = 0;
    bool hard_ = false;
    int burst_ = 0, grace_ = 0;
    uint32_t state_ = 1;
};

} // namespace gt2::wear
