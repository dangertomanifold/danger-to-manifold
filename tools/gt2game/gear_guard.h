#pragma once
// A downshift that would throw the engine far over its limit, the money shift. The first pull of the lever does not go in and is a
// warning; a second one right after it does, and costs half a gearbox. A little over the limit is free, and so is tapping down the
// gears before a corner: on the brakes a pull within kGapBraking of the last refusal counts with it. A gearbox with a computer refuses every time.
// Reverse on the move goes the same way, only that it never goes in: a grind and a warning, then the damage.
// It changes the pad before the race sees it, so replays and the physics know nothing about the refusals.
#include "game/sim/drivetrain.h"
#include "gt2formats/replay.h"
#include <cstdlib>

namespace gt2game {
class GearGuard {
public:
    static constexpr double kMargin = 1.3; // of the rev limit, with an ordinary gearbox
    static constexpr int kGap = 15, kGapBraking = 40, kWindow = 90; // steps of 1/30 s
    static constexpr int kReverseSpeed = 22756; // 20 km/h; slower than that reverse works as it always did
    enum class What { kNothing, kRefused, kWarned, kForced, kReverseWarned, kReverseBroke };
    struct Car {
        int limitRpm = 0;
        double margin = kMargin;
        bool computer = false; // gt2formats/semi_auto.h, or the lockout of the shop (shift_lockout.h)
        bool guarded = false;  // an ordinary gearbox that can be warned about
        bool breaks = false;   // ... and broken
    };

    void Reset() { *this = {}; }
    int Gear() const { return gear_; } // the gear of the last forced shift
    static double RevsAt(const gt2::sim::CarBody& body, int gear) { // what the road speed makes of the engine in that gear
        return double(body.forwardSpeed) * body.revsPerSpeed[gear] / 4096 * 60 / 4096;
    }

    What Step(gt2::LogicalPad& pad, const gt2::sim::CarBody& body, const Car& car) {
        clock_++;
        if (const What what = StepReverse(pad, body, car); what != What::kNothing) return what;
        const bool pull = (pad.buttons & gt2::kPadShiftDown) != 0, fresh = pull && !pulled_;
        const int gate = pad.wheel ? pad.wheelGear : 0, gateBefore = gate_;
        pulled_ = pull, gate_ = gate;
        if (!pull) swallowed_ = false;
        const bool lever = gate >= 1 && gate <= 9; // an H-pattern, else a pull at a time
        const int gear = body.gear;
        if (body.transmissionMode != 1 || body.controlClass != 0 || body.raceState != 0 || body.penaltyFrames != 0 || body.missedGear || body.forwardGears < 3 || (!car.computer && !car.guarded) || car.limitRpm <= 0) {
            warned_ = -1, held_ = false;
            if (swallowed_) pad.buttons &= ~gt2::kPadShiftDown;
            return What::kNothing;
        }
        if (gear != lastGear_) warned_ = -1; // another gear since the warning: that was that
        lastGear_ = gear;
        if (swallowed_) { pad.buttons &= ~gt2::kPadShiftDown; return What::kNothing; }
        if (lever && gate != gateBefore) held_ = false;
        const int want = lever ? gate - 2 : gear - 1;
        if (lever ? gate < 3 : !fresh || (pad.buttons & gt2::kPadShiftUp)) return What::kNothing;
        if (want < 1 || want >= gear || RevsAt(body, want) <= car.limitRpm * (car.computer ? 1.0 : car.margin)) { held_ = false; return What::kNothing; }
        const auto refuse = [&](What what) {
            if (lever) held_ = true, pad.wheelGear = uint8_t(gear + 2);
            else swallowed_ = true, pad.buttons &= ~gt2::kPadShiftDown;
            return what;
        };
        if (lever && (held_ || gate == gateBefore)) return refuse(What::kNothing); // it still leans on the gate
        if (car.computer) return refuse(What::kRefused);
        const bool brakes = body.brake > 0x400;
        const int since = warned_ < 0 ? kWindow + 1 : clock_ - warned_, gap = brakes ? kGapBraking : kGap;
        if (car.breaks && since >= gap && since <= kWindow) { warned_ = -1, gear_ = want; return What::kForced; }
        if (brakes || since > kWindow) warned_ = clock_; // on the brakes every pull starts the wait again
        return refuse(What::kWarned);
    }

private:
    What StepReverse(gt2::LogicalPad& pad, const gt2::sim::CarBody& body, const Car& car) {
        const bool lever = pad.wheel && pad.wheelGear == 2, asks = lever || (pad.buttons & gt2::kPadReverse), fresh = asks && !asked_;
        asked_ = asks;
        // The automatic (mode 0) has an interlock, whoever owns the car.
        const bool locked = car.computer || body.transmissionMode == 0;
        if (!asks || body.gear == 0 || body.controlClass != 0 || body.raceState != 0 || body.penaltyFrames != 0 || (!locked && !car.guarded) || body.forwardSpeed <= kReverseSpeed) return What::kNothing;
        pad.buttons &= ~gt2::kPadReverse;
        if (lever) pad.wheelGear = body.transmissionMode == 0 ? 10 : uint8_t(body.gear + 2);
        if (!fresh) return What::kNothing;
        pad.buttons &= ~gt2::kPadShiftDown; // one thing at a time
        if (locked) return What::kRefused;
        const bool brakes = body.brake > 0x400;
        const int since = reversed_ < 0 ? kWindow + 1 : clock_ - reversed_;
        if (car.breaks && since >= (brakes ? kGapBraking : kGap) && since <= kWindow) { reversed_ = -1; return What::kReverseBroke; }
        if (brakes || since > kWindow) reversed_ = clock_;
        return What::kReverseWarned;
    }

    int reversed_ = -1; // the last warning about reverse
    bool asked_ = false;
    int clock_ = 0, warned_ = -1, gate_ = -1, gear_ = 0, lastGear_ = 0;
    bool pulled_ = false, swallowed_ = false, held_ = false;
};
} // namespace gt2game
