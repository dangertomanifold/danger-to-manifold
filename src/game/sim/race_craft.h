#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "game/sim/ai_driver.h"
#include "game/sim/race_flags.h"

namespace gt2::sim {

// Race craft: what the "Advanced" AI does about the cars around it. The console's driver sees its neighbours within 20 m,
// jumps between three fixed lines and lifts when it closes in. This layer looks at the whole field once per step and gives
// every AI car a sideways offset from the racing line and a speed limit: it sits in the slipstream, picks a side (the
// inside of the next corner first), leaves a car's width to whoever is beside it, does not turn in on a car that is
// still there, covers the inside once per straight, and now and then a driver runs wide. The offset stays between the
// course's own overtaking lines, so it never leaves the road. No randomness beyond the persona's pure hash; the state
// lives in RaceSim, a replay repeats it.
struct AiCraft {
    bool active = false;
    int32_t lateral = 0;             // 1/4096 m from the racing line, positive to the left
    int32_t speedCap = 0x7FFFFFFF;   // 1/4096 m/s: not into the car ahead
    int16_t pace = 0x1000;           // on the corner targets: a dive, a tighter line or a mistake
};

struct RaceCraftState {
    double target = 0;     // the offset it steers for, m
    double follow = 0;     // that offset as the car manages to follow it
    double drift = 0;      // where cars really run beside the line here (cut in, wide out), m
    int side = 0;          // +1 passing on the left, -1 on the right
    int rival = -1;        // the car being passed
    int hold = 0;          // steps before it may change its mind
    int stuck = 0;         // steps behind the same car
    int covered = -1;      // the section for which it covered the inside
    double cover = 0;
    bool set = false;
};

struct RaceCraftCar { // one car as the others see it (metres, m/s)
    bool racing = false;   // on the road, not in the pits, on the grid or finished
    bool drives = false;   // this layer drives it
    double distance = 0, lateral = 0, speed = 0, front = 0, rear = 0, width = 0;
};

class RaceCraft {
public:
    void Reset(size_t cars) { states_.assign(cars, {}), orders_.assign(cars, {}), seen_.assign(cars, {}); }
    bool Empty() const { return states_.empty(); }
    // `personas[i]` null = a car this layer does not drive.
    void Update(const AiContext& context, std::span<const CarBody* const> cars, std::span<const AiPersona* const> personas, const RaceFlags& flags, double stepSeconds);
    const AiCraft& Of(size_t car) const { return orders_[car]; }
    std::vector<RaceCraftState>& States() { return states_; }
    const std::vector<RaceCraftState>& States() const { return states_; }
    const std::vector<RaceCraftCar>& Seen() const { return seen_; }

private:
    std::vector<RaceCraftState> states_;
    std::vector<AiCraft> orders_;
    std::vector<RaceCraftCar> seen_;
};

// Signed distance (m, left positive) of a point from `line` at `distance` (16.16 m); false without the line.
bool LateralFromLine(const AiCourseData& course, int32_t line, int32_t hint, int32_t distance, int32_t x, int32_t y, double& lateral);

} // namespace gt2::sim
