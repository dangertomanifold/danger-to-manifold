#pragma once
// An H-pattern lever of a racing wheel needs its clutch: pushed into a gate without it the teeth grind and the car stays in
// neutral, until the clutch goes down, the lever comes back or the revs meet those of the gear. It changes the pad before the
// race sees it, so replays and the physics know nothing about it.
#include "game/sim/drivetrain.h"
#include "platform/input/wheel.h"
#include <cmath>
#include <cstdlib>

namespace gt2game {
class WheelGearbox {
public:
    void Reset() { in_ = -1; }
    // True while the gears grind.
    bool Apply(gt2::LogicalPad& pad, const gt2::sim::CarBody& body, const gt2::input::wheel::Settings& settings) {
        const int gate = pad.wheelGear;
        if (!settings.crunch || settings.gearbox != 2 || !settings.useClutch || !settings.axes[gt2::input::wheel::Clutch].Valid(false) || !pad.wheel || body.transmissionMode != 1 || gate > 9 || gate < 1) { in_ = -1; return false; }
        if (gate == 1 || gate == in_ || in_ < 0 || gate - 2 > body.forwardGears || pad.clutch >= kClutch || std::abs(body.forwardSpeed) < 4096 || RevsMatch(body, gate - 2)) { in_ = gate; return false; }
        pad.wheelGear = 1;
        return true;
    }
private:
    static constexpr int kClutch = 120; // of 255: the plate lets go
    static bool RevsMatch(const gt2::sim::CarBody& body, int gear) {
        gt2::sim::CarBody meshed = body;
        meshed.gear = uint8_t(gear);
        const double wanted = gt2::sim::EngineSpeedFromWheels(meshed);
        return wanted > 0 && std::abs(body.engineSpeed - wanted) < wanted * .12;
    }
    int in_ = -1; // the gate the lever is in; -1 = the first one is free
};
}
