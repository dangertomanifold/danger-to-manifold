#pragma once
// When the anti-lock brakes and the traction control really work, for their lamps on the gauges. Only reads the car.
#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include "game/sim/car_body.h"
#include "game/sim/fixed.h"
#include "game/sim/trig.h"

namespace gt2::sim {
// A wheel slips past the best of its tyre under the pedal: the anti-lock pass (ApplyBrakeAssist) is giving its pressure back.
inline bool AbsWorks(const CarBody& b) {
    if (b.lockUps || b.brake < 0x400 || b.forwardSpeed < 2 * 4096) return false; // about 7 km/h: the last metre is no work
    for (int w = 0; w < (b.handbrake > 0x200 ? 2 : 4); w++)
        if (b.wheels[w].load != 0 && b.wheels[w].slipRatio > b.tyres[w / 2].peakSlipRatioPos) return true;
    return false;
}
// The driven wheels spin and it takes gas away from the foot: ApplyTractionControl.
inline bool TcsWorks(const CarBody& b) {
    if (b.tcsFalloffGain == 0 || b.clutchState != 1 || b.throttle <= 0x200 || b.effectiveThrottle >= b.throttle - b.throttle / 20) return false;
    for (const auto& w : b.wheels) if (w.load != 0 && w.slipRatio < -0xCC) return true; // not the rev limiter
    return false;
}

// The car turns further than it goes and it brakes one front wheel: the stability pass of ApplyBrakeAssist. As SlideMeasures (physics_core.cpp) has it.
inline bool EspWorks(const CarBody& b) {
    if (b.asmYawGain == 0 || b.forwardSpeed <= 0) return false;
    const int32_t angle = Atan2(-b.lateralSpeed, b.forwardSpeed);
    if (angle == 0 || (angle > 0 ? b.yawRate > 0 : b.yawRate < 0)) return false;
    const int32_t excess = std::min(0x1000, Mul12ShiftFloor(std::abs(angle), b.forwardSpeed, 2)) - b.asmYawThreshold;
    return excess > 0 && b.asmYawGain * excess >> 9 > 0x100; // less than a touch of the pedal is no work
}

// A lamp flashes as long as its system works and never for a blink too short to see. 30 steps a second.
class AidLamp {
public:
    void Step(bool works) {
        if (works) left_ = kHold;
        else if (left_ > 0) left_--;
        phase_ = left_ ? (phase_ + 1) % (2 * kFlash) : -1;
    }
    bool Lit() const { return left_ > 0 && phase_ < kFlash; }
    bool Busy() const { return left_ > 0; }

private:
    static constexpr int kFlash = 4, kHold = 2 * kFlash; // nearly four flashes a second
    int left_ = 0, phase_ = -1;
};

// The three of one car, after each step. What they show: 0 = dark, 1 = between two flashes, 2 = lit. A system that was
// switched off is lit all the time, as in a real car; one the car does not have is never lit.
struct AidLamps {
    AidLamp abs, tcs, esp;
    void Step(const CarBody& b) { abs.Step(AbsWorks(b)), tcs.Step(TcsWorks(b)), esp.Step(EspWorks(b)); }
    static int Shown(const AidLamp& lamp, bool has, bool off) { return !has ? 0 : off ? 2 : !lamp.Busy() ? 0 : lamp.Lit() ? 2 : 1; }
};
} // namespace gt2::sim
