#pragma once
// The Banger Cup in the race: what a car's step says about its driving, and what its worn parts do to it (gt2formats/banger_wear.h).
#include <algorithm>
#include <cmath>
#include <utility>

#include "game/sim/race_sim.h"
#include "gt2formats/banger_wear.h"

namespace gt2::banger {
struct Racer {
    Car car;
    sim::RaceSim::Chassis base, now; // as it came; with what the race has done to it
    double share = 0;                // of the race
    int gear = 0;
    bool stopped = false;
};
struct News { int part = -1; bool changed = false, died = false; }; // has just become tired or broken; `now` is another; the engine is done for

inline sim::RaceSim::Chassis Worsened(sim::RaceSim::Chassis worn, const Car& car) { // in three steps from tired to broken
    static constexpr int kDrag[] = {0, 7, 14, 20}, kPipe[] = {0, 3, 5, 7}, kGrind[] = {0, 25, 40, 60}, kMiss[] = {0, 0, 0, 20}, kStop[] = {0, 25, 38, 58}, kGrip[] = {0, 5, 9, 15}, kFade[] = {0, 90, 70, 50};
    const auto level = [&](int part) { return car.Broken(part) ? 3 : car.Tired(part) ? std::min(2, 1 + int((car.Used(part) - kTired) / .15)) : 0; };
    worn.more.drag += kDrag[level(kEngine)] + kPipe[level(kExhaust)];
    worn.more.grind = std::max(worn.more.grind, kGrind[level(kGearbox)]), worn.more.miss = std::max(worn.more.miss, kMiss[level(kGearbox)]);
    worn.brakes = uint8_t(std::max<int>(worn.brakes, kStop[level(kBrakes)]));
    if (const int at = kFade[level(kBrakes)]) worn.fadeAt = worn.fadeAt ? std::min(worn.fadeAt, at) : at;
    for (uint8_t* axle : {&worn.front, &worn.rear}) *axle = uint8_t(std::min(34, *axle + kGrip[level(kTyres)]));
    return worn;
}

inline News Step(Racer& r, const sim::CarBody& body, double lapLength, int laps) { // after the race's step; lapLength: 16.16 m
    News news;
    if (r.stopped || body.finishFlag != 0) return news;
    Driving now;
    const double share = body.lap < 1 ? 0 : std::clamp((double(body.lap - 1) * lapLength + body.courseDistance) / (lapLength * laps), 0.0, 1.0);
    now.share = std::clamp(share - r.share, 0.0, .01), r.share = std::max(r.share, share);
    now.revs = double(body.engineRpm) / std::max<int>(1, body.revLimitRpm), now.throttle = std::clamp(body.throttle / 4096.0, 0.0, 1.0), now.brake = std::clamp(body.brake / 4096.0, 0.0, 1.0);
    for (const auto& wheel : body.wheels) {
        const double aside = std::abs(wheel.slipAngle) * 90. / 0x400;
        if (wheel.load > 0 && (std::min(aside, std::abs(180 - aside)) > 6 || std::abs(wheel.slipRatio) > 0x400)) now.slide += .25;
    }
    now.shifted = std::exchange(r.gear, int(body.gear)) != body.gear;
    news.part = r.car.Step(now);
    news.died = r.stopped = r.car.Dead();
    if (const auto worn = Worsened(r.base, r.car); !(worn == r.now)) r.now = worn, news.changed = true;
    return news;
}
} // namespace gt2::banger
